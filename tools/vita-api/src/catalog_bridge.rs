//! Internal bridge. Callers supply valid NUL-terminated strings for the duration of the call.
use std::{ffi::{CStr,c_char},io::ErrorKind};
#[no_mangle]
pub unsafe extern "C" fn vita_catalog_export(path:*const c_char,build:*const c_char,out:*const c_char)->u32{
    if path.is_null()||build.is_null()||out.is_null(){return 1;}
    std::panic::catch_unwind(||{
        let (Ok(path),Ok(build),Ok(out))=(CStr::from_ptr(path).to_str(),CStr::from_ptr(build).to_str(),CStr::from_ptr(out).to_str())else{return 1;};
        match crate::elf::write_class_catalog(path,build,out){
            Ok(())=>0,
            Err(e)=>match e.kind(){ErrorKind::NotFound=>2,ErrorKind::PermissionDenied=>3,ErrorKind::AlreadyExists=>4,ErrorKind::InvalidData=>5,_=>6}
        }
    }).unwrap_or(7)
}
#[cfg(test)] mod tests{
    use super::*;
    #[test]fn nulls_are_rejected(){assert_eq!(unsafe{vita_catalog_export(std::ptr::null(),std::ptr::null(),std::ptr::null())},1);}
    #[test]fn missing_file_reported(){
        let p=std::ffi::CString::new("/vita-nonexistent-input/file.so").unwrap();
        let b=std::ffi::CString::new("1234").unwrap();let o=std::ffi::CString::new("/vita-nonexistent-output.tsv").unwrap();
        assert_eq!(unsafe{vita_catalog_export(p.as_ptr(),b.as_ptr(),o.as_ptr())},2);
    }
}
#[no_mangle]
pub unsafe extern "C" fn vita_symbol_catalog_export(path:*const c_char,build:*const c_char,out:*const c_char)->u32{
    if path.is_null()||build.is_null()||out.is_null(){return 1;}
    std::panic::catch_unwind(||{
        let (Ok(path),Ok(build),Ok(out))=(CStr::from_ptr(path).to_str(),CStr::from_ptr(build).to_str(),CStr::from_ptr(out).to_str())else{return 1;};
        match crate::elf::write_symbol_catalog(path,build,out){
            Ok(())=>0,
            Err(e)=>match e.kind(){ErrorKind::NotFound=>2,ErrorKind::PermissionDenied=>3,ErrorKind::AlreadyExists=>4,ErrorKind::InvalidData=>5,_=>6}
        }
    }).unwrap_or(7)
}
