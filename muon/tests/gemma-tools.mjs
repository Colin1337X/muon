import test from "node:test";
import assert from "node:assert/strict";
import {gemmaRoleplay, requestedRoleplayTool, validateToolBatch, visibleGemmaText} from "../web/gemma-tools.mjs";

const makeCall = (id, name, args) => ({id, type: "function", function: {name, arguments: args}});
const roll = makeCall("roll1", "roll_dice", '{"count":2,"sides":6}');

test("Gemma thought segments are removed from visible tool responses", () => {
    assert.equal(visibleGemmaText("<|channel>thought\nHidden analysis<channel|>Blue."), "Blue.");
    assert.equal(visibleGemmaText("<|channel>thought\nunfinished hidden analysis"), "");
});

test("accepts declared arguments and rejects unknown, malformed, or out-of-range calls", () => {
    assert.deepEqual(validateToolBatch([roll]), [{id: "roll1", name: "roll_dice", value: {count: 2, sides: 6}}]);
    for (const args of ['{"count":2}', '{"count":"2","sides":6}', '{"count":11,"sides":6}',
        '{"count":2,"sides":6,"extra":true}', '{"count":2,"sides":6,"__proto__":{}}', '[2,6]', 'bad JSON'])
        assert.throws(() => validateToolBatch([makeCall("roll1", "roll_dice", args)]), /schema/);
    assert.throws(() => validateToolBatch([makeCall("other", "unknown", "{}")]), /unknown tool/);
    assert.throws(() => validateToolBatch([roll, roll]), /invalid call ID/);
});

function mockEngine(...responses) {
    const requests = [];
    return {requests, chat: {completions: {async create(request) {
        requests.push(structuredClone(request));
        return (async function* () {
            for (const choice of responses.shift()) yield {choices: [choice]};
        })();
    }}}};
}

const request = {messages: [{role: "system", content: "Narrate."}, {role: "user", content: "Roll dice."}]};
const signal = new AbortController().signal;

test("assembles streamed tool arguments and sends the result back to Gemma", async () => {
    const engine = mockEngine([
        {delta: {tool_calls: [{...roll, index: 0, function: {name: "roll_dice", arguments: '{"count":2,'}}]}},
        {finish_reason: "tool_calls", delta: {tool_calls: [{index: 0, function: {arguments: '"sides":6}'}}]}}
    ], [{finish_reason: "stop", delta: {content: "The total is seven."}}]);
    const replies = [], trace = [];
    const metrics = await gemmaRoleplay(engine, request, signal, text => replies.push(text),
        async () => ({rolls: [3, 4], total: 7}), async line => trace.push(line));
    assert.deepEqual(replies, ["The total is seven."]);
    assert.equal(metrics.clean, true);
    assert.deepEqual(engine.requests[1].messages.at(-1), {
        role: "tool", tool_call_id: "roll1", content: '{"rolls":[3,4],"total":7}'
    });
    assert.match(trace[0], /roll_dice.*total/);
});

test("invalid arguments in a batch prevent every call from reaching dispatch", async () => {
    const engine = mockEngine([{finish_reason: "tool_calls", delta: {tool_calls: [
        {...roll, index: 0}, {...makeCall("roll2", "roll_dice", '{"count":0,"sides":6}'), index: 1}
    ]}}]);
    let dispatched = 0;
    await assert.rejects(gemmaRoleplay(engine, request, signal, () => {}, async () => ++dispatched, async () => {}), /schema/);
    assert.equal(dispatched, 0);
});

test("ordinary play can request a specific tool without naming its function", () => {
    assert.deepEqual(requestedRoleplayTool("I roll two six-sided dice to see if I fix it."),
        {name: "roll_dice", count: 2, sides: 6});
    assert.deepEqual(requestedRoleplayTool("Roll a d20."), {name: "roll_dice", count: 1, sides: 20});
    assert.deepEqual(requestedRoleplayTool("Where am I right now?"), {name: "inspect_world"});
    assert.equal(requestedRoleplayTool('Rowan asks, "Where am I?"'), null);
});

test("a natural dice request forces one native call and rejects a changed die before running it", async () => {
    const cue = "I roll two six-sided dice.";
    const engine = mockEngine([{finish_reason: "tool_calls", delta: {tool_calls: [{...roll, index: 0}]}}],
        [{finish_reason: "stop", delta: {content: "Seven."}}]);
    const receipts = [];
    await gemmaRoleplay(engine, request, signal, () => {}, async () => ({rolls: [3, 4], total: 7}),
        async (_, receipt) => receipts.push(receipt), cue);
    assert.deepEqual(engine.requests[0].tool_choice, {type: "function", function: {name: "roll_dice"}});
    assert.equal(engine.requests[1].tool_choice, "none");
    assert.deepEqual(receipts, ["2d6 · 3 + 4 = 7"]);

    const changed = makeCall("roll1", "roll_dice", '{"count":2,"sides":8}');
    const invalid = mockEngine([{finish_reason: "tool_calls", delta: {tool_calls: [{...changed, index: 0}]}}]);
    let dispatched = 0;
    await assert.rejects(gemmaRoleplay(invalid, request, signal, () => {}, async () => ++dispatched, async () => {}, cue),
        /did not match/);
    assert.equal(dispatched, 0);
});
