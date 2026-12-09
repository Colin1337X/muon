const MAX_CALLS = 4;
const MAX_ROUNDS = 3;
const MAX_ARGUMENTS = 2048;

const definitions = [
    {
        name: "inspect_world",
        description: "Read the current fictional world's room, exits, weather, characters and items. Call when asked to look up established world state.",
        parameters: {
            type: "object",
            properties: {
                offset: {type: "integer", minimum: 0, maximum: 10000, description: "Optional pagination offset."}
            },
            additionalProperties: false
        }
    },
    {
        name: "roll_dice",
        description: "Roll dice for the player's fictional tabletop action. Call when the player asks for dice. Report the actual tool result.",
        parameters: {
            type: "object",
            properties: {
                count: {type: "integer", minimum: 1, maximum: 10},
                sides: {type: "integer", minimum: 2, maximum: 100}
            },
            required: ["count", "sides"],
            additionalProperties: false
        }
    }
];
const tools = definitions.map(definition => ({type: "function", function: definition}));
const schemas = new Map(definitions.map(({name, parameters}) => [name, parameters]));
const diceWords = new Map("one two three four five six seven eight nine ten".split(" ").map((word, index) => [word, index + 1]));
diceWords.set("a", 1);
diceWords.set("twenty", 20);
diceWords.set("hundred", 100);

export function requestedRoleplayTool(cue) {
    const text = (cue ?? "").trim().toLowerCase();
    const roll = text.match(/^(?:(?:i|please|can you|could you|let's|i'll)\s+)?roll\s+(.+)/);
    if (roll) {
        const notation = roll[1].match(/^(?:(\d+)\s*|a\s+)?d(\d+)\b/);
        const words = roll[1].match(/^(\d+|[a-z]+)\s+(\d+|[a-z]+)[ -]sided\s+dic?e\b/);
        if (notation || words) {
            const count = notation ? Number(notation[1] ?? 1) : diceWords.get(words[1]) ?? Number(words[1]);
            const sides = notation ? Number(notation[2]) : diceWords.get(words[2]) ?? Number(words[2]);
            if (Number.isSafeInteger(count) && Number.isSafeInteger(sides)) return {name: "roll_dice", count, sides};
        }
    }
    if (/^(?:where am i\b|which room am i\b|what exits\b|which exits\b|where can i go\b|(?:please\s+)?check (?:the )?world map\b)/.test(text))
        return {name: "inspect_world"};
    return null;
}

export function visibleGemmaText(text) {
    return text.replace(/<\|channel>thought\b[\s\S]*?(?:<channel\|>|$)/g, "").trim();
}

export function validateToolBatch(calls) {
    if (!Array.isArray(calls) || !calls.length || calls.length > MAX_CALLS || calls.includes(undefined))
        throw new Error("Gemma returned an invalid number of tool calls.");
    const seen = new Set();
    return calls.map(call => {
        const name = call?.function?.name;
        const args = call?.function?.arguments;
        const schema = schemas.get(name);
        if (!schema || call.type !== "function" || typeof call.id !== "string" ||
            !/^[a-zA-Z0-9_-]{1,96}$/.test(call.id) || seen.has(call.id))
            throw new Error("Gemma requested an unknown tool or returned an invalid call ID.");
        seen.add(call.id);
        const invalid = () => new Error("Gemma returned arguments outside the schema for " + name + ".");
        if (typeof args !== "string" || args.length > MAX_ARGUMENTS) throw invalid();
        let value;
        try { value = JSON.parse(args); } catch { throw invalid(); }
        if (!value || typeof value !== "object" || Array.isArray(value)) throw invalid();
        for (const key of schema.required ?? []) if (!Object.hasOwn(value, key)) throw invalid();
        for (const [key, argument] of Object.entries(value)) {
            if (!Object.hasOwn(schema.properties, key)) throw invalid();
            const property = schema.properties[key];
            if (property.type !== "integer" || !Number.isSafeInteger(argument) ||
                argument < property.minimum || argument > property.maximum) throw invalid();
        }
        return {id: call.id, name, value};
    });
}

function collectCalls(calls, fragments) {
    for (const delta of fragments ?? []) {
        const index = delta.index;
        if (!Number.isInteger(index) || index < 0 || index >= MAX_CALLS)
            throw new Error("Gemma returned an invalid tool call index.");
        const call = calls[index] ??= {id: "", type: "function", function: {name: "", arguments: ""}};
        if (delta.type !== undefined) call.type = delta.type;
        call.id += delta.id ?? "";
        call.function.name += delta.function?.name ?? "";
        call.function.arguments += delta.function?.arguments ?? "";
        if (call.id.length > 96 || call.function.name.length > 64 || call.function.arguments.length > MAX_ARGUMENTS)
            throw new Error("Gemma returned an oversized tool call.");
    }
}

export async function gemmaRoleplay(engine, request, signal, onDelta, dispatch, trace, cue) {
    const messages = [...request.messages];
    const requested = requestedRoleplayTool(cue);
    if (requested?.name === "roll_dice" &&
        (requested.count < 1 || requested.count > 10 || requested.sides < 2 || requested.sides > 100))
        throw new Error("Choose 1–10 dice with 2–100 sides each.");
    messages[0] = {...messages[0], content: messages[0].content +
        "\n\nUse a declared function when the player asks to roll dice or inspect stored world state. " +
        "Use the actual dice results and established exits. Give only exit names when no directions are recorded. " +
        "After a tool result, continue in plain in-character prose using that result." +
        (requested?.name === "roll_dice" ? "\nThe player explicitly requested count=" + requested.count +
            " and sides=" + requested.sides + ". Call roll_dice with those exact arguments." : "")};
    const metrics = {input: 0, output: 0, clean: false};
    const seen = new Set();
    for (let round = 0; round <= MAX_ROUNDS; round++) {
        signal.throwIfAborted();
        const choose = round === 0 && requested ? {type: "function", function: {name: requested.name}} :
            round === MAX_ROUNDS || requested ? "none" : "auto";
        const stream = await engine.chat.completions.create({...request, messages,
            tools, tool_choice: choose, stream: true,
            stream_options: {include_usage: true}});
        let finish, text = "", reasoning = "";
        const calls = [];
        for await (const packet of stream) {
            signal.throwIfAborted();
            const choice = packet.choices?.[0];
            if (choice?.finish_reason) finish = choice.finish_reason;
            text += choice?.delta?.content ?? "";
            reasoning += choice?.delta?.reasoning_content ?? "";
            if (text.length + reasoning.length > 2 * 1024 * 1024) throw new Error("Gemma’s reply exceeds Muon’s output limit.");
            collectCalls(calls, choice?.delta?.tool_calls);
            metrics.input += packet.usage?.prompt_tokens ?? 0;
            metrics.output += packet.usage?.completion_tokens ?? 0;
        }
        if (!calls.length && finish !== "tool_calls") {
            if (requested && round === 0) throw new Error("Gemma did not complete the requested tool call.");
            if (/<\|tool_(?:call|response)>/.test(text)) throw new Error("Gemma returned an incomplete tool call.");
            onDelta(visibleGemmaText(text), reasoning);
            metrics.clean = finish === "stop";
            return metrics;
        }
        let batch;
        try {
            if (finish !== "tool_calls" || choose === "none" || calls.includes(undefined))
                throw new Error("Gemma returned an incomplete tool call or reached the turn’s tool limit.");
            batch = validateToolBatch(calls);
            if (batch.some(call => seen.has(call.id))) throw new Error("Gemma reused a tool call ID.");
            if (requested && (batch.length !== 1 || batch[0].name !== requested.name ||
                (requested.name === "roll_dice" && (batch[0].value.count !== requested.count ||
                    batch[0].value.sides !== requested.sides))))
                throw new Error("Gemma’s tool call did not match the player’s request.");
        } catch (error) {
            await trace("rejected: " + error.message);
            throw error;
        }
        messages.push({role: "assistant", content: visibleGemmaText(text) || null, tool_calls: calls});
        for (const call of batch) {
            signal.throwIfAborted();
            seen.add(call.id);
            const value = await dispatch(call);
            const result = JSON.stringify(value);
            const receipt = call.name === "roll_dice" ?
                `${call.value.count}d${call.value.sides} · ${value.rolls.join(" + ")} = ${value.total}` :
                value.error ? "World lookup unavailable" : "Checked world state";
            await trace(call.name + " " + JSON.stringify(call.value) + " → " + result, receipt);
            messages.push({role: "tool", tool_call_id: call.id, content: result});
        }
    }
    throw new Error("Gemma reached the turn’s tool limit.");
}

export function rollDice({count, sides}) {
    const rolls = [];
    const sample = new Uint32Array(1);
    const limit = 2 ** 32 - (2 ** 32 % sides);
    while (rolls.length < count) {
        crypto.getRandomValues(sample);
        if (sample[0] < limit) rolls.push(1 + sample[0] % sides);
    }
    return {rolls, total: rolls.reduce((sum, roll) => sum + roll, 0)};
}
