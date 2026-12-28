// Browser WebAudio PCM16 playback host for SAL WebAssembly modules (zero dependencies, ES2022).
const clampInt = (value, minimum, maximum, fallback) => {
  const numeric = Number(value);
  if (!Number.isFinite(numeric)) return fallback;
  return Math.max(minimum, Math.min(maximum, Math.trunc(numeric)));
};

const resolveAudioContextCtor = (env) =>
  env?.AudioContext ??
  env?.window?.AudioContext ??
  globalThis.AudioContext ??
  globalThis.webkitAudioContext ??
  null;

export function createSalAudioHost(getMemory, env = {}) {
  let nextHandle = 1n;
  const contexts = new Map();

  return {
    sal_audio_open(sampleRate, channels) {
      const rate = clampInt(sampleRate, 8000, 384000, 44100);
      const channelCount = clampInt(channels, 1, 8, 2);
      const Ctor = resolveAudioContextCtor(env);
      let context = null;
      if (typeof Ctor === "function") {
        try {
          context = new Ctor({ sampleRate: rate });
        } catch {
          try {
            context = new Ctor();
          } catch {
            return -1n;
          }
        }
      }
      const handle = nextHandle++;
      contexts.set(handle, {
        context,
        sampleRate: rate,
        channels: channelCount,
        offlineBuffers: [],
      });
      return handle;
    },

    sal_audio_play_pcm16(handle, samplesPtr, sampleCount, sampleRate, channels) {
      const entry = contexts.get(BigInt(handle));
      if (!entry) return -1n;
      const memory = typeof getMemory === "function" ? getMemory() : null;
      const ptr = Number(samplesPtr);
      const totalSamples = Math.trunc(Number(sampleCount));
      const channelCount = clampInt(channels, 1, 8, entry.channels);
      const rate = clampInt(sampleRate, 8000, 384000, entry.sampleRate);
      if (!memory || !memory.buffer || !Number.isFinite(ptr) || ptr < 0 || totalSamples <= 0) {
        return -2n;
      }
      const frameCount = Math.floor(totalSamples / channelCount);
      const byteLength = frameCount * channelCount * 2;
      if (frameCount <= 0 || ptr + byteLength > memory.buffer.byteLength) return -2n;

      const view = new DataView(memory.buffer, ptr, byteLength);
      const planar = Array.from({ length: channelCount }, () => new Float32Array(frameCount));
      for (let frame = 0; frame < frameCount; frame += 1) {
        for (let ch = 0; ch < channelCount; ch += 1) {
          const raw = view.getInt16((frame * channelCount + ch) * 2, true);
          planar[ch][frame] = raw / 32768;
        }
      }

      if (!entry.context) {
        entry.offlineBuffers.push({ sampleRate: rate, channels: channelCount, frameCount, planar });
        env?.onOfflineAudio?.({ sampleRate: rate, channels: channelCount, frameCount, planar });
        return 0n;
      }
      try {
        if (entry.context.state === "suspended" && typeof entry.context.resume === "function") {
          Promise.resolve(entry.context.resume()).catch(() => {});
        }
        const audioBuffer = entry.context.createBuffer(channelCount, frameCount, rate);
        for (let ch = 0; ch < channelCount; ch += 1) {
          if (typeof audioBuffer.copyToChannel === "function") {
            audioBuffer.copyToChannel(planar[ch], ch);
          } else {
            audioBuffer.getChannelData(ch).set(planar[ch]);
          }
        }
        const source = entry.context.createBufferSource();
        source.buffer = audioBuffer;
        source.connect(entry.context.destination);
        source.start(0);
        return 0n;
      } catch {
        return -3n;
      }
    },

    sal_audio_close(handle) {
      const key = BigInt(handle);
      const entry = contexts.get(key);
      if (!entry) return -1n;
      contexts.delete(key);
      if (entry.context && typeof entry.context.close === "function") {
        Promise.resolve(entry.context.close()).catch(() => {});
      }
      return 0n;
    },
  };
}
