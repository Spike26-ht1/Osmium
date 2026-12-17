//! Read-only ELF64 little endian inspector. Does not load or execute the file.
use std::fs::File;
use std::io::{self, Read, Seek, SeekFrom};
use std::path::Path;

#[derive(Debug)]
pub struct Report {
    pub machine: u16,
    pub build_id: Option<String>,
    pub dynamic_symbols: u64,
    pub defined_functions: u64,
    pub defined_objects: u64,
    pub vtables: u64,
    pub typeinfo: u64,
    pub load_segments: Vec<Segment>,
    pub matches: Vec<Symbol>,
}
#[derive(Debug)]
pub struct Segment { pub vaddr: u64, pub memory_size: u64, pub flags: u32 }
#[derive(Debug)]
pub struct Symbol { pub name: String, pub value: u64, pub size: u64, pub defined: bool }
fn invalid() -> io::Error { io::Error::new(io::ErrorKind::InvalidData,"unsupported or malformed ELF") }
fn u16le(b: &[u8], n: usize) -> u16 { u16::from_le_bytes(b[n..n+2].try_into().unwrap()) }
fn u32le(b: &[u8], n: usize) -> u32 { u32::from_le_bytes(b[n..n+4].try_into().unwrap()) }
fn u64le(b: &[u8], n: usize) -> u64 { u64::from_le_bytes(b[n..n+8].try_into().unwrap()) }
fn range(off: u64, len: u64, total: u64) -> io::Result<()> {
    if off.checked_add(len).is_some_and(|end| end <= total) { Ok(()) } else { Err(invalid()) }
}
fn read_at(f: &mut File, off: u64, len: usize, total: u64) -> io::Result<Vec<u8>> {
    range(off,len as u64,total)?; f.seek(SeekFrom::Start(off))?;
    let mut b = vec![0;len]; f.read_exact(&mut b)?; Ok(b)
}
fn entry_off(base:u64,index:u64,stride:u64)->io::Result<u64>{
    base.checked_add(index.checked_mul(stride).ok_or_else(invalid)?).ok_or_else(invalid)
}
fn notes(b: &[u8]) -> io::Result<Option<String>> {
    let mut at=0usize;
    while b.len().saturating_sub(at)>=12 {
        let names=u32le(b,at) as usize; let desc=u32le(b,at+4) as usize; let kind=u32le(b,at+8);
        at+=12;
        let aligned=|n:usize| n.checked_add(3).map(|v|v&!3).ok_or_else(invalid);
        let name_end=at.checked_add(names).ok_or_else(invalid)?;
        let desc_start=at.checked_add(aligned(names)?).ok_or_else(invalid)?;
        let desc_end=desc_start.checked_add(desc).ok_or_else(invalid)?;
        let next=desc_start.checked_add(aligned(desc)?).ok_or_else(invalid)?;
        if next>b.len() || name_end>b.len() || desc_end>b.len(){return Err(invalid());}
        if kind==3 && &b[at..name_end]==b"GNU\0" && desc>0 && desc<=64 {
            return Ok(Some(b[desc_start..desc_end].iter().map(|x|format!("{x:02x}")).collect::<Vec<_>>().join("")));
        }
        at=next;
    }
    Ok(None)
}
pub fn inspect(path: impl AsRef<Path>, filter: Option<&str>) -> io::Result<Report> {
    let mut file=File::open(path)?; let total=file.metadata()?.len();
    let h=read_at(&mut file,0,64,total)?;
    if &h[..7]!=b"\x7fELF\x02\x01\x01" || u16le(&h,52)!=64 {return Err(invalid());}
    let ph=u64le(&h,32); let sh=u64le(&h,40); let pn=u16le(&h,56) as u64; let sn=u16le(&h,60) as u64;
    let ps=u16le(&h,54) as u64; let ss=u16le(&h,58) as u64;
    if (pn!=0 && ps!=56) || (sn!=0 && ss!=64) || pn==65535 || (sn==0 && sh!=0){return Err(invalid());}
    range(ph,pn*ps,total)?; range(sh,sn*ss,total)?;
    let mut r=Report{machine:u16le(&h,18),build_id:None,dynamic_symbols:0,defined_functions:0,defined_objects:0,vtables:0,typeinfo:0,load_segments:vec![],matches:vec![]};
    for i in 0..pn {
        let p=read_at(&mut file,entry_off(ph,i,ps)?,56,total)?;
        let off=u64le(&p,8); let file_size=u64le(&p,32); let mem=u64le(&p,40);
        match u32le(&p,0){
            1 => {range(off,file_size,total)?; if file_size>mem{return Err(invalid());} r.load_segments.push(Segment{vaddr:u64le(&p,16),memory_size:mem,flags:u32le(&p,4)});},
            4 if r.build_id.is_none() && file_size<=1024*1024 => {r.build_id=notes(&read_at(&mut file,off,file_size as usize,total)?)?;},
            _=>{}
        }
    }
    for i in 0..sn {
        let s=read_at(&mut file,entry_off(sh,i,ss)?,64,total)?;
        if u32le(&s,4)!=11 {continue;}
        let off=u64le(&s,24);let size=u64le(&s,32);let link=u32le(&s,40) as u64;
        if link>=sn || u64le(&s,56)!=24 || size%24!=0 || size>64*1024*1024 {return Err(invalid());}
        let st=read_at(&mut file,entry_off(sh,link,ss)?,64,total)?;
        let str_size=u64le(&st,32);
        if u32le(&st,4)!=3 || str_size>64*1024*1024 {return Err(invalid());}
        let strings=read_at(&mut file,u64le(&st,24),str_size as usize,total)?;
        let symbols=read_at(&mut file,off,size as usize,total)?;
        for sym in symbols.chunks_exact(24){
            r.dynamic_symbols+=1;
            let defined=u16le(sym,6)!=0; let kind=sym[4]&15;
            if defined && kind==2 {r.defined_functions+=1;}
            if defined && kind==1 {r.defined_objects+=1;}
            let start=u32le(sym,0) as usize;
            let tail=strings.get(start..).ok_or_else(invalid)?;
            let end=tail.iter().position(|&x|x==0).ok_or_else(invalid)?;
            let name=&tail[..end];
            if defined && name.starts_with(b"_ZTV"){r.vtables+=1;}
            if defined && name.starts_with(b"_ZTI"){r.typeinfo+=1;}
            if r.matches.len()<50 && filter.is_some_and(|f| !f.is_empty() && String::from_utf8_lossy(name).contains(f)){
                r.matches.push(Symbol{name:String::from_utf8_lossy(name).into_owned(),value:u64le(sym,8),size:u64le(sym,16),defined});
            }
        }
    }
    Ok(r)
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test] fn build_id_and_truncation() {
        let b=[4,0,0,0,4,0,0,0,3,0,0,0,b'G',b'N',b'U',0,0x12,0x34,0xab,0xcd];
        assert_eq!(notes(&b).unwrap().as_deref(),Some("1234abcd"));
        assert!(notes(&b[..19]).is_err());
        assert!(range(u64::MAX,1,u64::MAX).is_err());
    }
    #[test] fn inspect_host_elf() {
        #[cfg(target_os="linux")]
        { let r=inspect(std::env::current_exe().unwrap(),None).unwrap(); assert!(!r.load_segments.is_empty()); }
    }
}
