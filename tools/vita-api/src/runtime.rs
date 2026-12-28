//! Process-local metrics. RSS is for the whole process, not one mod.
#[repr(C)]
#[derive(Debug, Default, PartialEq, Eq)]
pub struct MemorySnapshot { pub valid: u32, pub reserved: u32, pub rss_kib: u64, pub virtual_kib: u64, pub threads: u64 }
pub const RSS_VALID:u32=1;
pub const VIRTUAL_VALID:u32=2;
pub const THREADS_VALID:u32=4;
pub fn parse_status(status:&str)->MemorySnapshot{
    let mut result=MemorySnapshot::default();
    for line in status.lines(){
        if let Some((name,rest))=line.split_once(':'){
            let mut parts=rest.split_whitespace();
            let Some(value)=parts.next().and_then(|v|v.parse::<u64>().ok()) else {continue;};
            match name{
                "VmRSS" if parts.next()==Some("kB") => {result.rss_kib=value;result.valid|=RSS_VALID;},
                "VmSize" if parts.next()==Some("kB") => {result.virtual_kib=value;result.valid|=VIRTUAL_VALID;},
                "Threads"=>{result.threads=value;result.valid|=THREADS_VALID;},
                _=>{}
            }
        }
    }
    result
}
#[no_mangle]
pub extern "C" fn vita_api_version()->u32 { 1 }
#[no_mangle]
pub extern "C" fn vita_memory_snapshot()->MemorySnapshot{
    std::fs::read_to_string("/proc/self/status").map(|s|parse_status(&s)).unwrap_or_default()
}
#[cfg(test)] mod tests {
 use super::*;
 #[test] fn status_units_and_unavailable(){
  let s=parse_status("VmRSS: 123 kB\nVmSize: 2000 kB\nThreads: 4\n");
  assert_eq!(s,MemorySnapshot{valid:7,reserved:0,rss_kib:123,virtual_kib:2000,threads:4});
  assert_eq!(parse_status("VmRSS: 8 bytes\nThreads: no\n").valid,0);
 }
}
