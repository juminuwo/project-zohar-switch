
// A separate symbol avoids changing webgpu.h or repurposing another window type.
#[no_mangle]
pub unsafe extern "C" fn probeCreateSurface(
    instance: native::WGPUInstance,
    window: *mut std::ffi::c_void,
) -> native::WGPUSurface {
    use raw_window_handle::{RawDisplayHandle, RawWindowHandle, HorizonDisplayHandle, HorizonWindowHandle};
    let context = &instance.as_ref().expect("invalid instance").context;
    let display = RawDisplayHandle::Horizon(HorizonDisplayHandle::new());
    let handle = RawWindowHandle::Horizon(HorizonWindowHandle::new(std::ptr::NonNull::new(window).unwrap()));
    let Ok(id) = context.instance_create_surface(Some(display),handle,None) else {
        return std::ptr::null();
    };
    Arc::into_raw(Arc::new(WGPUSurfaceImpl {
        context: context.clone(), id, data: Mutex::default(),
        has_surface_presented: Arc::default(),
    }))
}
