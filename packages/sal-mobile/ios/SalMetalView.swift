import Foundation
import Metal
import MetalKit
import QuartzCore
import UIKit

/// MetalKit host view bridging iOS 60/120fps ProMotion rendering, touch/gesture input,
/// and G3 Metal 3 MTLDevice handoff to `libsal_app.a`.
public final class SalMetalView: MTKView, MTKViewDelegate {
    private var appHandle: SalAppHandle?
    private var commandQueue: MTLCommandQueue?
    private var startTimestamp: CFTimeInterval = CACurrentMediaTime()
    private var previousTimestamp: CFTimeInterval = CACurrentMediaTime()
    private var frameCounter: Int32 = 0
    private var pointerHorizontal: Float = 0.5
    private var pointerVertical: Float = 0.5
    private var pointerDown: UInt32 = 0
    private var gestureScale: Float = 1.0
    public var appBundleIdentifier: String = Bundle.main.bundleIdentifier ?? "org.sallang.app"

    public override init(frame frameRect: CGRect, device: MTLDevice?) {
        super.init(frame: frameRect, device: device ?? MTLCreateSystemDefaultDevice())
        configureMetalHost()
    }

    public required init(coder: NSCoder) {
        super.init(coder: coder)
        if self.device == nil { self.device = MTLCreateSystemDefaultDevice() }
        configureMetalHost()
    }

    deinit { shutdownSalApp() }

    private func configureMetalHost() {
        guard let metalDevice = self.device, let queue = metalDevice.makeCommandQueue() else { return }
        self.commandQueue = queue
        self.colorPixelFormat = .bgra8Unorm
        self.depthStencilPixelFormat = .depth32Float
        self.framebufferOnly = true
        self.isMultipleTouchEnabled = true
        self.preferredFramesPerSecond = UIScreen.main.maximumFramesPerSecond >= 120 ? 120 : 60
        self.delegate = self
        let pinch = UIPinchGestureRecognizer(target: self, action: #selector(handlePinch(_:)))
        pinch.cancelsTouchesInView = false
        addGestureRecognizer(pinch)

        let devicePtr = Unmanaged.passUnretained(metalDevice as AnyObject).toOpaque()
        let queuePtr = Unmanaged.passUnretained(queue as AnyObject).toOpaque()
        sal_mtl_register_external_device(devicePtr, queuePtr)
        let layerPtr = Unmanaged.passUnretained(self.layer).toOpaque()
        let shaderPath = Bundle.main.resourceURL?.appendingPathComponent("shaders").path ?? ""
        appBundleIdentifier.withCString { bundleCString in
            shaderPath.withCString { shaderCString in
                var context = SalMetalContext(
                    mtl_device: devicePtr, mtl_command_queue: queuePtr, mtl_layer: layerPtr,
                    pixel_format: UInt32(self.colorPixelFormat.rawValue),
                    preferred_frames_per_second: UInt32(self.preferredFramesPerSecond),
                    drawable_width: Int32(max(1, Int(self.drawableSize.width))),
                    drawable_height: Int32(max(1, Int(self.drawableSize.height))),
                    scale_factor: Float(self.contentScaleFactor),
                    bundle_id: bundleCString, shader_directory: shaderCString)
                self.appHandle = sal_app_init(&context)
            }
        }
        let now = CACurrentMediaTime()
        self.startTimestamp = now
        self.previousTimestamp = now
    }

    public func shutdownSalApp() {
        if let handle = self.appHandle {
            self.appHandle = nil
            sal_app_shutdown(handle)
        }
    }

    public func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) {
        guard let handle = self.appHandle else { return }
        sal_app_resize(handle, Int32(max(1, Int(size.width))), Int32(max(1, Int(size.height))), Float(view.contentScaleFactor))
    }

    public func draw(in view: MTKView) {
        guard let handle = self.appHandle, let drawable = view.currentDrawable,
              let passDescriptor = view.currentRenderPassDescriptor else { return }
        let now = CACurrentMediaTime()
        let delta = max(Float(1.0 / 240.0), Float(now - self.previousTimestamp))
        let elapsed = Float(now - self.startTimestamp)
        self.previousTimestamp = now
        var input = SalGpuFrameInput(
            time_seconds: elapsed, delta_seconds: delta,
            width: Int32(max(1, Int(view.drawableSize.width))),
            height: Int32(max(1, Int(view.drawableSize.height))),
            pointer_horizontal: self.pointerHorizontal, pointer_vertical: self.pointerVertical,
            pointer_down: self.pointerDown, key_code: 0,
            gamepad_horizontal: self.gestureScale - 1.0, gamepad_vertical: 0.0,
            frame_index: self.frameCounter, reserved_flags: 0)
        self.frameCounter &+= 1
        let drawablePtr = Unmanaged.passUnretained(drawable as AnyObject).toOpaque()
        let passPtr = Unmanaged.passUnretained(passDescriptor).toOpaque()
        _ = sal_app_frame(handle, &input, drawablePtr, passPtr)
    }

    private func updatePointer(from touches: Set<UITouch>, pressed: Bool) {
        if let touch = touches.first {
            let point = touch.location(in: self)
            self.pointerHorizontal = Float(min(1.0, max(0.0, point.x / max(1.0, self.bounds.width))))
            self.pointerVertical = Float(min(1.0, max(0.0, point.y / max(1.0, self.bounds.height))))
        }
        self.pointerDown = pressed ? 1 : 0
    }

    public override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) { updatePointer(from: touches, pressed: true) }
    public override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) { updatePointer(from: touches, pressed: true) }
    public override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { updatePointer(from: touches, pressed: false) }
    public override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { updatePointer(from: touches, pressed: false) }
    @objc private func handlePinch(_ recognizer: UIPinchGestureRecognizer) {
        self.gestureScale = (recognizer.state == .ended || recognizer.state == .cancelled) ? 1.0 : Float(recognizer.scale)
    }
}
