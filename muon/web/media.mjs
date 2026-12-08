const AUDIO_RATE = 16000;
const MAX_AUDIO_SAMPLES = 30 * AUDIO_RATE;

export async function prepareMedia(kind, file) {
    if (!file.size || file.size > 24 * 1024 ** 2) throw new Error("Choose a media file up to 24 MiB.");
    if (kind === "image") {
        if (!["image/png", "image/jpeg", "image/webp"].includes(file.type))
            throw new Error("Choose a PNG, JPEG or WebP image.");
        const bitmap = await createImageBitmap(file);
        try {
            const scale = Math.min(1, 768 / Math.max(bitmap.width, bitmap.height));
            const canvas = document.createElement("canvas");
            canvas.width = Math.max(1, Math.round(bitmap.width * scale));
            canvas.height = Math.max(1, Math.round(bitmap.height * scale));
            const drawing = canvas.getContext("2d", {alpha: false});
            drawing.fillStyle = "#fff";
            drawing.fillRect(0, 0, canvas.width, canvas.height);
            drawing.drawImage(bitmap, 0, 0, canvas.width, canvas.height);
            return {type: "image_url", image_url: {url: canvas.toDataURL("image/jpeg", 0.9)}};
        } finally {
            bitmap.close();
        }
    }
    if (kind !== "audio") throw new Error("Choose an image or audio clip.");
    const decoder = new OfflineAudioContext(1, 1, AUDIO_RATE);
    const audio = await decoder.decodeAudioData(await file.arrayBuffer());
    if (audio.length < 161 || audio.length > MAX_AUDIO_SAMPLES)
        throw new Error("Choose audio between 0.011 and 30 seconds.");
    const mono = new Float32Array(audio.length);
    for (let channel = 0; channel < audio.numberOfChannels; channel++) {
        const samples = audio.getChannelData(channel);
        for (let i = 0; i < samples.length; i++) mono[i] += samples[i] / audio.numberOfChannels;
    }
    return {type: "input_audio", input_audio: {format: "pcm_f32", data: mono, sample_rate: AUDIO_RATE}};
}

export function validMedia(parts) {
    if (!Array.isArray(parts) || !parts.length || parts.length > 2 ||
        new Set(parts.map(part => part?.type)).size !== parts.length) return false;
    return parts.every(part => {
        if (part?.type === "image_url") {
            const url = part.image_url?.url;
            return typeof url === "string" && url.length <= 1024 * 1024 && /^data:image\/jpeg;base64,[A-Za-z0-9+/]+=*$/.test(url);
        }
        const audio = part?.input_audio;
        return part?.type === "input_audio" && audio?.format === "pcm_f32" && audio.sample_rate === AUDIO_RATE &&
            audio.data instanceof Float32Array && audio.data.length >= 161 && audio.data.length <= MAX_AUDIO_SAMPLES &&
            audio.data.every(Number.isFinite);
    });
}
