async function checkedFetch(url, signal) {
    const response = await fetch(url, {signal, credentials: "omit", redirect: "error"});
    if (!response.ok) throw new Error("Source returned HTTP " + response.status + ".");
    return response;
}

async function text(response, limit = 2 * 1024 * 1024) {
    const reader = response.body.pipeThrough(new TextDecoderStream()).getReader();
    let result = "";
    try {
        for (;;) {
            const part = await reader.read();
            if (part.done) return result;
            result += part.value;
            if (result.length > limit) throw new Error("Source exceeds the reader limit.");
        }
    } finally {
        await reader.cancel().catch(() => {});
    }
}

export async function research(mode, query, signal, clean) {
    const report = {query: query.value, sources: [], fetched_at: new Date().toISOString()};
    try {
        const search = encodeURIComponent(query.value);
        if (mode === "web-read") {
            const url = new URL(query.value);
            if (url.protocol !== "https:" || url.port || url.username || url.password || url.hostname === "localhost")
                throw new Error("Use a public HTTPS source URL.");
            const response = await checkedFetch(url, signal);
            const type = response.headers.get("content-type") || "";
            if (!/^text\/(html|plain)\b/i.test(type)) throw new Error("Choose an HTML or plain-text source.");
            const body = await text(response);
            report.sources.push({engine: "Direct", title: url.hostname, url: url.href,
                excerpt: type.startsWith("text/html") ? await clean(body) : body.slice(0, 1800)});
        } else if (query.engine === "wiktionary") {
            report.engine = "Wiktionary";
            const response = await checkedFetch("https://en.wiktionary.org/api/rest_v1/page/definition/" + search, signal);
            const groups = (await response.json()).en ?? [];
            const senses = [];
            for (const group of groups) {
                for (const definition of group.definitions ?? []) {
                    const plain = await clean(definition.definition);
                    if (plain) senses.push({part_of_speech: group.partOfSpeech, definition: plain});
                    if (senses.length === 12) break;
                }
                if (senses.length === 12) break;
            }
            if (senses.length) report.sources.push({engine: report.engine, title: query.value,
                url: "https://en.wiktionary.org/wiki/" + search, english_senses: senses,
                excerpt: senses.map((sense, index) => (index + 1) + ". " + sense.definition).join("\n").slice(0, 1800)});
        } else if (query.range) {
            report.engine = "Hacker News";
            report.range = query.range;
            const hours = {hour: 1, day: 24, week: 168, month: 720, year: 8760}[query.range];
            const cutoff = Math.floor(Date.now() / 1000) - hours * 3600;
            const params = new URLSearchParams({query: query.value, tags: "story", hitsPerPage: "5",
                numericFilters: "created_at_i>" + cutoff});
            const response = await checkedFetch("https://hn.algolia.com/api/v1/search_by_date?" + params, signal);
            for (const item of (await response.json()).hits ?? []) {
                if (!/^\d+$/.test(item.objectID) || !item.title || item.created_at_i < cutoff) continue;
                report.sources.push({engine: report.engine, title: item.title,
                    url: "https://news.ycombinator.com/item?id=" + item.objectID,
                    source_date: item.created_at, excerpt: item.story_text ? await clean(item.story_text) : item.title});
            }
        } else {
            report.engine = "Wikipedia";
            const base = "https://en.wikipedia.org";
            const params = new URLSearchParams({action: "query", generator: "search", gsrsearch: query.value,
                gsrlimit: "5", prop: "extracts|info", exintro: "1", explaintext: "1", exchars: "1800",
                inprop: "url", format: "json", origin: "*"});
            const response = await checkedFetch(base + "/w/api.php?" + params, signal);
            const pages = Object.values((await response.json()).query?.pages ?? {}).sort((a, b) => a.index - b.index);
            report.sources = pages.filter(page => page.fullurl?.startsWith(base + "/")).map(page => ({
                engine: report.engine, title: page.title, url: page.fullurl, excerpt: page.extract
            }));
        }
        if (!report.sources.length && !report.error) report.error = "No matching sources.";
    } catch (error) {
        if (signal.aborted) throw signal.reason;
        report.error = mode === "web-read" ? "This page is unavailable to the browser reader. Check its CORS policy." : error.message;
    }
    report.sources.forEach((source, index) => { source.id = index + 1; });
    return report;
}
