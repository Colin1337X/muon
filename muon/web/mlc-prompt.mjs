export function mlcPrompt(messages, template) {
    const systemMessage = messages.filter(message => message.role === "system").map(message => message.content).join("\n");
    const system = systemMessage || template.system_message || "";
    const header = system || template.render_empty_system_message !== false ?
        (template.system_template ?? "{system_message}").replace("{system_message}", () => system) : "";
    const turns = messages.filter(message => message.role !== "system").map(({role, content}, index) => {
        if (typeof content !== "string" || typeof template.roles[role] !== "string")
            throw new Error("This MLC chat template does not support that prompt message.");
        const text = (template.role_templates?.[role] ?? "{"+role+"_message}")
            .replace("{"+role+"_message}", () => content).replace("{function_string}", "");
        const prefix = index === 0 && header && template.add_role_after_system_message === false ?
            "" : template.roles[role] + (template.role_content_sep ?? ": ");
        return prefix + text + template.seps[index % template.seps.length];
    });
    return header + turns.join("") + template.roles.assistant + (template.role_empty_sep ?? ": ");
}
