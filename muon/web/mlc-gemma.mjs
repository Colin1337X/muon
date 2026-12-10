const turnEnd = "<turn|>\n";
const callStart = "<|tool_call>";
const callEnd = "<tool_call|>";
const modelTurn = "<|turn>model\n";
const namedTool = request => request.tool_choice?.function?.name;
const toolPrefix = request => namedTool(request) ? callStart + "call:" + namedTool(request) : "";
const tools = request => (request.tool_choice === "none" ? [] : request.tools ?? [])
    .map(tool => tool.function).filter(tool => !namedTool(request) || namedTool(request) === tool.name);

// Gemma uses unquoted identifiers and a dedicated delimiter for literal strings.
function gemmaValue(value) {
    if (typeof value === "string")
        return value.includes("<") ? JSON.stringify(value).replaceAll("<", "\\u003c") : '<|"|>' + value + '<|"|>';
    if (Array.isArray(value)) return "[" + value.map(gemmaValue).join(",") + "]";
    if (value && typeof value === "object")
        return "{" + Object.entries(value).sort(([a], [b]) => a.localeCompare(b))
            .map(([key, item]) => (/^\w+$/.test(key) ? key : gemmaValue(key)) + ":" + gemmaValue(item)).join(",") + "}";
    return JSON.stringify(value ?? null);
}

function toolSchema({type, properties, required}) {
    return {type: type.toUpperCase(),
        ...(properties && {properties: Object.fromEntries(Object.entries(properties).map(([key, field]) =>
            [key, {...toolSchema(field), ...(field.description && {description: field.description})}]))}),
        ...(required && {required})};
}

export function gemmaPrompt(request) {
    const {messages, response_format} = request;
    let system = messages.filter(message => message.role === "system").map(message => message.content).join("\n");
    if (response_format?.type === "json_object") system +=
        "\nReturn only one JSON object matching this schema. Omit Markdown fences.\n" + (response_format.schema ?? "");
    const declarations = tools(request).map(tool => "<|tool>declaration:" + tool.name +
        gemmaValue({description: tool.description, parameters: toolSchema(tool.parameters)}) + "<tool|>").join("");
    let prompt = system || declarations ? "<|turn>system\n" + system.trim() + declarations + turnEnd : "";
    const pending = new Map();
    let openModelTurn = false;
    for (const message of messages) {
        if (message.role === "system") continue;
        if (message.role === "tool") {
            const name = pending.get(message.tool_call_id);
            if (!name) throw new Error("Missing Gemma tool call for this result.");
            pending.delete(message.tool_call_id);
            prompt += "<|tool_response>response:" + name + gemmaValue(JSON.parse(message.content)) + "<tool_response|>";
            continue;
        }
        if (pending.size) throw new Error("Missing response to a Gemma tool call.");
        if (openModelTurn) prompt += turnEnd;
        openModelTurn = false;
        if (message.role === "user") prompt += "<|turn>user\n" + message.content.trim() + turnEnd;
        else if (message.role === "assistant") {
            prompt += modelTurn + (message.content?.trim() ?? "");
            for (const call of message.tool_calls ?? []) {
                pending.set(call.id, call.function.name);
                prompt += callStart + "call:" + call.function.name +
                    gemmaValue(JSON.parse(call.function.arguments)) + callEnd;
            }
            openModelTurn = pending.size > 0;
            if (!openModelTurn) prompt += turnEnd;
        } else throw new Error("Unsupported role in a Gemma text prompt.");
    }
    if (pending.size) throw new Error("Missing response to a Gemma tool call.");
    return prompt + (openModelTurn ? "" : modelTurn) + toolPrefix(request);
}

export function gemmaReply(request, output, finished) {
    const allowed = tools(request);
    if (!finished || !allowed.length) return {content: output};
    const calls = [];
    const content = (toolPrefix(request) + output).replace(
        /<\|tool_call>call:([A-Za-z0-9_-]+)\s*(\{(?:(?:<\|"\|>[\s\S]*?<\|"\|>)|"(?:[^"\\]|\\.)*"|(?!<\|"\|>|<tool_call\|>|")[\s\S])*?\})\s*<tool_call\|>/g,
        (_, name, args) => {
            if (!allowed.some(tool => tool.name === name)) throw new Error("Gemma called an unavailable tool.");
            const json = args.replace(/<\|"\|>([\s\S]*?)<\|"\|>|"(?:[^"\\]|\\.)*"|[A-Za-z_][\w.-]*(?=\s*:)/g,
                (matched, quoted) => quoted !== undefined ? JSON.stringify(quoted) :
                    matched.startsWith('"') ? matched : JSON.stringify(matched));
            calls.push({index: calls.length, id: "call_" + crypto.randomUUID(), type: "function",
                function: {name, arguments: JSON.stringify(JSON.parse(json))}});
            return "";
        }).trim();
    if (content.includes(callStart) || (namedTool(request) && !calls.length))
        throw new Error("Gemma generated an incomplete tool call.");
    return {content, ...(calls.length && {tool_calls: calls})};
}
