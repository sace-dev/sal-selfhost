// Pointer, touch, wheel, keyboard, HiDPI, and gamepad `GpuFrameInput` capture + `requestAnimationFrame` 60fps loop.
const FRAME_INPUT_BYTE_LENGTH = 48, TOUCH_DPI_BYTE_LENGTH = 32;
const floatScratch = new Float32Array(1), uintScratch = new Uint32Array(floatScratch.buffer);
const f32Bits = (value) => { floatScratch[0] = Number(value) || 0; return BigInt(uintScratch[0]); };

export function createInputTracker(target, options = {}) {
  const navigatorLike = options.navigator ?? globalThis.navigator, windowLike = options.window ?? globalThis.window;
  const readScale = () => Math.max(1, Number(windowLike?.devicePixelRatio ?? 1));
  const state = {
    timeSeconds: 0, deltaSeconds: 1 / 60, width: options.width ?? 1280, height: options.height ?? 720,
    pointerHorizontal: 0.5, pointerVertical: 0.5, pointerDown: false, keyCode: 0, gamepadHorizontal: 0, gamepadVertical: 0,
    frameIndex: 0, scaleFactor: readScale(), touchCount: 0, primaryTouchHorizontal: 0.5, primaryTouchVertical: 0.5,
    scrollDeltaHorizontal: 0, scrollDeltaVertical: 0,
  };
  const syncDimensions = () => {
    if (typeof options.syncSize === "function") {
      const sized = options.syncSize();
      if (sized && sized.width > 0 && sized.height > 0) { state.width = sized.width; state.height = sized.height; state.scaleFactor = sized.dpr ?? readScale(); return; }
    }
    state.scaleFactor = readScale();
    const cw = Number(target?.width ?? 0), ch = Number(target?.height ?? 0);
    if (cw > 0 && ch > 0) { state.width = Math.round(cw); state.height = Math.round(ch); }
  };
  const setCoords = (clientX, clientY) => {
    const rect = target?.getBoundingClientRect?.() ?? { left: 0, top: 0, width: state.width, height: state.height };
    state.pointerHorizontal = Math.min(1, Math.max(0, (Number(clientX) - rect.left) / Math.max(1, rect.width)));
    state.pointerVertical = Math.min(1, Math.max(0, (Number(clientY) - rect.top) / Math.max(1, rect.height)));
    return [state.pointerHorizontal, state.pointerVertical];
  };
  const syncTouch = (touches, pressed) => {
    state.touchCount = touches.length;
    if (touches.length > 0) { const [h, v] = setCoords(touches[0].clientX, touches[0].clientY); state.primaryTouchHorizontal = h; state.primaryTouchVertical = v; if (pressed !== null) state.pointerDown = pressed; }
    else if (pressed !== null) { state.pointerDown = false; }
  };
  const onPointerMove = (e) => setCoords(e.clientX, e.clientY), onPointerDown = (e) => { setCoords(e.clientX, e.clientY); state.pointerDown = true; }, onPointerUp = () => { state.pointerDown = false; };
  const onTouchStart = (e) => syncTouch(e?.touches ?? e?.changedTouches ?? [], true), onTouchMove = (e) => syncTouch(e?.touches ?? e?.changedTouches ?? [], null);
  const onTouchEnd = (e) => syncTouch(e?.touches ?? [], (e?.touches?.length ?? 0) > 0);
  const onWheel = (e) => { state.scrollDeltaHorizontal += Number(e?.deltaX ?? 0); state.scrollDeltaVertical += Number(e?.deltaY ?? 0); };
  const onKeyDown = (e) => { state.keyCode = Number(e.keyCode ?? e.key?.charCodeAt?.(0) ?? 0); }, onKeyUp = () => { state.keyCode = 0; }, onResize = () => syncDimensions();
  const targetEvents = [
    ["pointermove", onPointerMove], ["pointerdown", onPointerDown], ["pointerup", onPointerUp],
    ["touchstart", onTouchStart, { passive: true }], ["touchmove", onTouchMove, { passive: true }],
    ["touchend", onTouchEnd, { passive: true }], ["touchcancel", onTouchEnd, { passive: true }], ["wheel", onWheel, { passive: true }],
  ];
  for (const [ev, fn, opt] of targetEvents) target?.addEventListener?.(ev, fn, opt);
  windowLike?.addEventListener?.("keydown", onKeyDown); windowLike?.addEventListener?.("keyup", onKeyUp); windowLike?.addEventListener?.("resize", onResize);
  return {
    state, refreshScale() { syncDimensions(); },
    pollGamepad() {
      for (const pad of navigatorLike?.getGamepads?.() ?? []) {
        if (pad && pad.connected && Array.isArray(pad.axes)) { state.gamepadHorizontal = Number(pad.axes[0] ?? 0); state.gamepadVertical = Number(pad.axes[1] ?? 0); return; }
      }
      state.gamepadHorizontal = 0; state.gamepadVertical = 0;
    },
    dispose() {
      for (const [ev, fn] of targetEvents) target?.removeEventListener?.(ev, fn);
      windowLike?.removeEventListener?.("keydown", onKeyDown); windowLike?.removeEventListener?.("keyup", onKeyUp); windowLike?.removeEventListener?.("resize", onResize);
    },
  };
}

export function readInputField(tracker, fieldIndex) {
  const field = Number(fieldIndex), s = tracker.state;
  if (field === 0) { tracker.refreshScale?.(); tracker.pollGamepad(); return BigInt(s.width | 0); }
  if (field === 1) { tracker.refreshScale?.(); return BigInt(s.height | 0); }
  if (field === 2) return f32Bits(s.pointerHorizontal);
  if (field === 3) return f32Bits(s.pointerVertical);
  if (field === 4) return s.pointerDown ? 1n : 0n;
  if (field === 5) return BigInt(s.keyCode | 0);
  if (field === 6) { tracker.refreshScale?.(); return f32Bits(s.scaleFactor); }
  if (field === 7) return BigInt(s.touchCount | 0);
  if (field === 8) return f32Bits(s.primaryTouchHorizontal);
  if (field === 9) return f32Bits(s.primaryTouchVertical);
  if (field === 10) { const v = f32Bits(s.scrollDeltaVertical); s.scrollDeltaVertical = 0; s.scrollDeltaHorizontal = 0; return v; }
  return field === 11 ? f32Bits(s.scrollDeltaHorizontal) : 0n;
}

export function packFrameInput(memory, byteOffset, input) {
  if (!memory || byteOffset < 0 || byteOffset + FRAME_INPUT_BYTE_LENGTH > memory.buffer.byteLength) return -1;
  const view = new DataView(memory.buffer, byteOffset, FRAME_INPUT_BYTE_LENGTH);
  view.setFloat32(0, input.timeSeconds, true); view.setFloat32(4, input.deltaSeconds, true);
  view.setInt32(8, input.width | 0, true); view.setInt32(12, input.height | 0, true);
  view.setFloat32(16, input.pointerHorizontal, true); view.setFloat32(20, input.pointerVertical, true);
  view.setUint32(24, input.pointerDown ? 1 : 0, true); view.setInt32(28, input.keyCode | 0, true);
  view.setFloat32(32, input.gamepadHorizontal, true); view.setFloat32(36, input.gamepadVertical, true);
  view.setInt32(40, input.frameIndex | 0, true); view.setUint32(44, 0, true);
  return 0;
}

export function packTouchDpiInput(memory, byteOffset, input) {
  if (!memory || byteOffset < 0 || byteOffset + TOUCH_DPI_BYTE_LENGTH > memory.buffer.byteLength) return -1;
  const view = new DataView(memory.buffer, byteOffset, TOUCH_DPI_BYTE_LENGTH);
  view.setFloat32(0, Number(input.scaleFactor ?? 1), true); view.setInt32(4, Number(input.touchCount ?? 0) | 0, true);
  view.setFloat32(8, Number(input.primaryTouchHorizontal ?? input.pointerHorizontal ?? 0.5), true); view.setFloat32(12, Number(input.primaryTouchVertical ?? input.pointerVertical ?? 0.5), true);
  view.setFloat32(16, Number(input.scrollDeltaHorizontal ?? 0), true); view.setFloat32(20, Number(input.scrollDeltaVertical ?? 0), true);
  view.setInt32(24, Number(input.width ?? 0) | 0, true); view.setInt32(28, Number(input.height ?? 0) | 0, true);
  return 0;
}

export function runGpuWindow(onFrame, options = {}) {
  const raf = options.requestAnimationFrame ?? globalThis.requestAnimationFrame ?? ((cb) => setTimeout(() => cb(performance.now()), 16));
  const cancelRaf = options.cancelAnimationFrame ?? globalThis.cancelAnimationFrame ?? clearTimeout;
  const now = options.now ?? (() => performance.now()), tracker = options.tracker ?? createInputTracker(options.canvas, options);
  let active = true, handle = 0; const startMs = now(); let previousMs = startMs;
  const step = () => {
    if (!active) return;
    const currentMs = now(); tracker.pollGamepad();
    tracker.state.timeSeconds = (currentMs - startMs) / 1000; tracker.state.deltaSeconds = Math.min(0.1, Math.max(0, (currentMs - previousMs) / 1000));
    previousMs = currentMs;
    if (onFrame(tracker.state) === false) { active = false; tracker.dispose(); return; }
    tracker.state.frameIndex += 1; handle = raf(step);
  };
  handle = raf(step);
  return { stop() { active = false; cancelRaf(handle); tracker.dispose(); } };
}
