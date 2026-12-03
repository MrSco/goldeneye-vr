// GoldenEye VR — Dedicated AudioWorklet consuming the lock-free SharedArrayBuffer
// 22050 Hz stereo s16 ring written by port/src/audio.c.
class GevrAudioProcessor extends AudioWorkletProcessor {
    constructor(options) {
        super();
        const o = (options && options.processorOptions) || {};
        this.sab = o.sab || null;
        this.ring = this.sab ? new Int16Array(this.sab, o.ringOffset, o.capacity * 2) : null;
        this.wArr = this.sab ? new Uint32Array(this.sab, o.wOffset, 1) : null;
        this.rArr = this.sab ? new Uint32Array(this.sab, o.rOffset, 1) : null;
        this.cap = o.capacity || 16384;
        this.mask = this.cap - 1;
        this.srcRate = o.srcRate || 22050;
        this.step = this.srcRate / sampleRate;
        this.frac = 0.0;
        this.prevL = 0.0;
        this.prevR = 0.0;
        this.curL = 0.0;
        this.curR = 0.0;
        this.primed = false;
    }

    process(_inputs, outputs) {
        const out = outputs[0];
        if (!out || out.length === 0) return true;
        const left = out[0];
        const right = out.length > 1 ? out[1] : null;
        const n = left.length;

        if (!this.ring || !this.wArr || !this.rArr) {
            left.fill(0);
            if (right) right.fill(0);
            return true;
        }

        const w = Atomics.load(this.wArr, 0) >>> 0;
        let r = Atomics.load(this.rArr, 0) >>> 0;
        let avail = (w - r) >>> 0;

        // Wait for ~20 ms (~440 frames) before starting playback after an underrun.
        if (!this.primed) {
            if (avail < 440) {
                for (let i = 0; i < n; i++) {
                    this.curL *= 0.9;
                    this.curR *= 0.9;
                    left[i] = this.curL;
                    if (right) right[i] = this.curR;
                }
                return true;
            }
            this.primed = true;
        }

        // If the writer fell too far ahead (e.g., background tab), skip stale audio.
        if (avail > this.cap - 512) {
            r = (w - 2048) >>> 0;
            avail = 2048;
        }

        const inv = 1.0 / 32768.0;
        for (let i = 0; i < n; i++) {
            this.frac += this.step;
            while (this.frac >= 1.0) {
                this.frac -= 1.0;
                if (avail > 0) {
                    const idx = (r & this.mask) * 2;
                    this.prevL = this.curL;
                    this.prevR = this.curR;
                    this.curL = this.ring[idx] * inv;
                    this.curR = this.ring[idx + 1] * inv;
                    r = (r + 1) >>> 0;
                    avail--;
                } else {
                    // Clickless exponential decay on underrun.
                    this.primed = false;
                    this.prevL = this.curL;
                    this.prevR = this.curR;
                    this.curL *= 0.9;
                    this.curR *= 0.9;
                }
            }
            const t = this.frac;
            left[i] = this.prevL + (this.curL - this.prevL) * t;
            if (right) right[i] = this.prevR + (this.curR - this.prevR) * t;
        }

        Atomics.store(this.rArr, 0, r);
        return true;
    }
}

registerProcessor('gevr-audio', GevrAudioProcessor);
