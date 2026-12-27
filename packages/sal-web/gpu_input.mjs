// Pointer, keyboard, and gamepad `GpuFrameInput` capture + `requestAnimationFrame` 60fps loop.
const FRAME_INPUT_BYTE_LENGTH = 48;

export function createInputTracker(target, options = {}) {
  const navigatorLike = options.navigator ?? globalThis.navigator;
  const state = {
    timeSeconds: 0,
    deltaSeconds: 1 / 60,
    width: options.width ?? 1280,
    height: options.height ?? 720,
    pointerHorizontal: 0.5,
    pointerVertical: 0.5,
    pointerDown: false,
    keyCode: 0,
    gamepadHorizontal: 0,
    gamepadVertical: 0,
    frameIndex: 0,
  };
  const onPointerMove = (event) => {
    const rect = target?.getBoundingClientRect?.() ?? { left: 0, top: 0, width: state.width, height: state.height };
    state.pointerHorizontal = Math.min(1, Math.max(0, (event.clientX - rect.left) / Math.max(1, rect.width)));
    state.pointerVertical = Math.min(1, Math.max(0, (event.clientY - rect.top) / Math.max(1, rect.height)));
  };
  const onPointerDown = (event) => { onPointerMove(event); state.pointerDown = true; };
  const onPointerUp = () => { state.pointerDown = false; };
  const onKeyDown = (event) => { state.keyCode = Number(event.keyCode ?? event.key?.charCodeAt?.(0) ?? 0); };
  const onKeyUp = () => { state.keyCode = 0; };
  target?.addEventListener?.("pointermove", onPointerMove);
  target?.addEventListener?.("pointerdown", onPointerDown);
  target?.addEventListener?.("pointerup", onPointerUp);
  globalThis.window?.addEventListener?.("keydown", onKeyDown);
  globalThis.window?.addEventListener?.("keyup", onKeyUp);
  return {
    state,
    pollGamepad() {
      const pads = navigatorLike?.getGamepads?.() ?? [];
      for (const pad of pads) {
        if (pad && pad.connected && Array.isArray(pad.axes)) {
          state.gamepadHorizontal = Number(pad.axes[0] ?? 0);
          state.gamepadVertical = Number(pad.axes[1] ?? 0);
          return;
        }
      }
      state.gamepadHorizontal = 0;
      state.gamepadVertical = 0;
    },
    dispose() {
      target?.removeEventListener?.("pointermove", onPointerMove);
      target?.removeEventListener?.("pointerdown", onPointerDown);
      target?.removeEventListener?.("pointerup", onPointerUp);
      globalThis.window?.removeEventListener?.("keydown", onKeyDown);
      globalThis.window?.removeEventListener?.("keyup", onKeyUp);
    },
  };
}

export function packFrameInput(memory, byteOffset, input) {
  if (!memory || byteOffset < 0 || byteOffset + FRAME_INPUT_BYTE_LENGTH > memory.buffer.byteLength) {
    return -1;
  }
  const view = new DataView(memory.buffer, byteOffset, FRAME_INPUT_BYTE_LENGTH);
  view.setFloat32(0, input.timeSeconds, true);
  view.setFloat32(4, input.deltaSeconds, true);
  view.setInt32(8, input.width | 0, true);
  view.setInt32(12, input.height | 0, true);
  view.setFloat32(16, input.pointerHorizontal, true);
  view.setFloat32(20, input.pointerVertical, true);
  view.setUint32(24, input.pointerDown ? 1 : 0, true);
  view.setInt32(28, input.keyCode | 0, true);
  view.setFloat32(32, input.gamepadHorizontal, true);
  view.setFloat32(36, input.gamepadVertical, true);
  view.setInt32(40, input.frameIndex | 0, true);
  view.setUint32(44, 0, true);
  return 0;
}

export function runGpuWindow(onFrame, options = {}) {
  const raf = options.requestAnimationFrame ?? globalThis.requestAnimationFrame ?? ((callback) => setTimeout(() => callback(performance.now()), 16));
  const cancelRaf = options.cancelAnimationFrame ?? globalThis.cancelAnimationFrame ?? clearTimeout;
  const now = options.now ?? (() => performance.now());
  const tracker = options.tracker ?? createInputTracker(options.canvas, options);
  let active = true;
  let handle = 0;
  const startMs = now();
  let previousMs = startMs;
  const step = () => {
    if (!active) return;
    const currentMs = now();
    tracker.pollGamepad();
    tracker.state.timeSeconds = (currentMs - startMs) / 1000;
    tracker.state.deltaSeconds = Math.min(0.1, Math.max(0, (currentMs - previousMs) / 1000));
    previousMs = currentMs;
    const keepRunning = onFrame(tracker.state);
    tracker.state.frameIndex += 1;
    if (keepRunning === false) {
      active = false;
      tracker.dispose();
      return;
    }
    handle = raf(step);
  };
  handle = raf(step);
  return {
    stop() {
      active = false;
      cancelRaf(handle);
      tracker.dispose();
    },
  };
}
