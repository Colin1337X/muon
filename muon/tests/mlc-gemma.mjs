import assert from "node:assert/strict";
import {test} from "node:test";
import {gemmaPrompt, gemmaReply} from "../web/mlc-gemma.mjs";
import {validateToolBatch} from "../web/gemma-tools.mjs";

const roll = {type: "function", function: {name: "roll_dice", parameters: {
    type: "object", properties: {count: {type: "integer"}, sides: {type: "integer"}}, required: ["count", "sides"]
}}};
const request = {messages: [{role: "user", content: "Roll two dice."}], tools: [roll],
    tool_choice: {type: "function", function: {name: "roll_dice"}}};

test("native Gemma renders tool declarations, decodes a call, and carries the result into the next prompt", () => {
    const prompt = gemmaPrompt(request);
    assert.match(prompt, /<\|tool>declaration:roll_dice/);
    assert(prompt.endsWith("<|turn>model\n<|tool_call>call:roll_dice"));
    const {tool_calls} = gemmaReply(request, "{count:2,sides:6}<tool_call|>", true);
    assert.deepEqual(validateToolBatch(tool_calls)[0].value, {count: 2, sides: 6});
    const [call] = tool_calls;
    const next = gemmaPrompt({...request, tool_choice: "none", messages: [...request.messages,
        {role: "assistant", tool_calls},
        {role: "tool", tool_call_id: call.id, content: '{"total":7}'}]});
    assert(next.endsWith("<|tool_response>response:roll_dice{total:7}<tool_response|>"));
});

test("native Gemma leaves argument enforcement to the shared schema and rejects incomplete calls", () => {
    const {tool_calls} = gemmaReply(request, "{count:20,sides:6}<tool_call|>", true);
    assert.throws(() => validateToolBatch(tool_calls), /outside the schema/);
    assert.throws(() => gemmaReply(request, "{count:2", true), /incomplete tool call/);
});
