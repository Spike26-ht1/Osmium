//! Read-only ELF64 little endian inspector. Does not load or execute the file.
use std::{fs::File, collections::BTreeMap};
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
    pub class_candidates: BTreeMap<String, u8>,
    pub class_catalog_truncated: bool,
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
    inspect_impl(path, filter, false, None)
}
pub fn inspect_classes(path: impl AsRef<Path>) -> io::Result<Report> { inspect_impl(path, None, true, None) }
fn inspect_impl(path: impl AsRef<Path>, filter: Option<&str>, catalog: bool, mut export:Option<(&str,&mut dyn io::Write)>) -> io::Result<Report> {
    let mut file=File::open(path)?; let total=file.metadata()?.len();
    let h=read_at(&mut file,0,64,total)?;
    if &h[..7]!=b"\x7fELF\x02\x01\x01" || u16le(&h,52)!=64 {return Err(invalid());}
    let ph=u64le(&h,32); let sh=u64le(&h,40); let pn=u16le(&h,56) as u64; let sn=u16le(&h,60) as u64;
    let ps=u16le(&h,54) as u64; let ss=u16le(&h,58) as u64;
    if (pn!=0 && ps!=56) || (sn!=0 && ss!=64) || pn==65535 || (sn==0 && sh!=0){return Err(invalid());}
    range(ph,pn*ps,total)?; range(sh,sn*ss,total)?;
    let mut r=Report{machine:u16le(&h,18),build_id:None,dynamic_symbols:0,defined_functions:0,defined_objects:0,vtables:0,typeinfo:0,load_segments:vec![],matches:vec![],class_candidates:BTreeMap::new(),class_catalog_truncated:false};
    for i in 0..pn {
        let p=read_at(&mut file,entry_off(ph,i,ps)?,56,total)?;
        let off=u64le(&p,8); let file_size=u64le(&p,32); let mem=u64le(&p,40);
        match u32le(&p,0){
            1 => {range(off,file_size,total)?; if file_size>mem{return Err(invalid());} r.load_segments.push(Segment{vaddr:u64le(&p,16),memory_size:mem,flags:u32le(&p,4)});},
            4 if r.build_id.is_none() && file_size<=1024*1024 => {r.build_id=notes(&read_at(&mut file,off,file_size as usize,total)?)?;},
            _=>{}
        }
    }
    let mut rows=0u64;
    let mut skipped=0u64;
    let mut bytes=0usize;
    if let Some((expected,w))=export.as_mut(){
        if expected.is_empty() || r.machine!=183 || r.build_id.as_deref()!=Some(*expected){return Err(invalid());}
        writeln!(w,"# schema=1 build_id={expected} evidence=elf_file only")?;
        writeln!(w,"table\tsymbol\tkind\tdefined\tvalue_hex\tsize\tbinding\tvisibility\tsection\tsegment_evidence\troot\tsubsystem_hint")?;
    }
    for i in 0..sn {
        let s=read_at(&mut file,entry_off(sh,i,ss)?,64,total)?;
        let table=u32le(&s,4);
        if table!=11 && !(table==2 && export.is_some()) {continue;}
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
            if let Some((_,w))=export.as_mut(){
                if !name.is_empty() {
                    if name.len()>4096 || rows>=300000 || bytes>=64*1024*1024 {skipped+=1;}
                    else{
                        let val=u64le(sym,8);let sz=u64le(sym,16);let section=u16le(sym,6);
                        let (root,hint)=symbol_hint(name);
                        let ty=match kind{2=>"function",1=>"object",6=>"tls",10=>"ifunc",0=>"notype",_=>"other"};
                        let segment=segment_evidence(&r.load_segments,defined,kind,section,val,sz);
                        // Escape control bytes including backslash, so every record stays one TSV line.
                        let safe:String=name.iter().map(|b|if (33..=126).contains(b)&&*b!=b'\\'{char::from(*b).to_string()}else{format!("\\x{b:02x}")}).collect();
                        let line=format!("{}\t{safe}\t{ty}\t{defined}\t{val:x}\t{sz}\t{}\t{}\t{section}\t{segment}\t{root}\t{hint}\n",if table==11{"dynsym"}else{"symtab"},sym[4]>>4,sym[5]&3);
                        if line.len()>64*1024*1024-bytes {skipped+=1;}else{w.write_all(line.as_bytes())?;bytes+=line.len();rows+=1;}
                    }
                }
            }
            if table!=11 {continue;}
            if defined && name.starts_with(b"_ZTV"){r.vtables+=1;}
            if defined && name.starts_with(b"_ZTI"){r.typeinfo+=1;}
            if catalog && defined { add_class(&mut r, name); }
            if r.matches.len()<50 && filter.is_some_and(|f| !f.is_empty() && String::from_utf8_lossy(name).contains(f)){
                r.matches.push(Symbol{name:String::from_utf8_lossy(name).into_owned(),value:u64le(sym,8),size:u64le(sym,16),defined});
            }
        }
    }
    if let Some((_,w))=export.as_mut(){
        writeln!(w,"# complete rows={rows} skipped={skipped} dynamic_symbols={}",r.dynamic_symbols)?;
    }
    Ok(r)
}
fn segment_evidence(segments:&[Segment],defined:bool,kind:u8,section:u16,val:u64,size:u64)->&'static str{
    if !defined{return "import";}
    if section>=0xff00 || kind==6{return "special";}
    let Some(end)=val.checked_add(size.max(1))else{return "outside"};
    for s in segments{
        if val>=s.vaddr && s.vaddr.checked_add(s.memory_size).is_some_and(|limit|end<=limit){
            return if s.flags&1!=0 {"executable_segment"}else{"mapped_segment"};
        }
    }
    "outside"
}
fn symbol_hint(name:&[u8])->(&'static str,&'static str){
    let Ok(s)=std::str::from_utf8(name)else{return ("unknown","unknown")};
    if let Some(rest)=s.strip_prefix("_Z"){
        let rest=rest.strip_prefix("TV").or_else(||rest.strip_prefix("TI")).unwrap_or(rest);
        return classify(rest);
    }
    // These are naming hints only, not proof of game subsystem or execution.
    if s.starts_with("Java_com_mojang_minecraftpe_"){return ("minecraft_jni","jni");}
    ("unknown","unknown")
}
pub fn write_symbol_catalog(path:impl AsRef<Path>,expected:&str,output:impl AsRef<Path>)->io::Result<()>{
    use std::io::{BufWriter,Write};
    let output=output.as_ref();
    let file=std::fs::OpenOptions::new().write(true).create_new(true).open(output)?;
    let mut w=BufWriter::new(file);
    let result=inspect_impl(path,None,false,Some((expected,&mut w))).and_then(|_|w.flush());
    drop(w);
    if result.is_err(){let _=std::fs::remove_file(output);}
    result
}
#[test]
fn function_metadata_evidence(){
    let segments=[Segment{vaddr:0x1000,memory_size:0x100,flags:5}];
    assert_eq!(segment_evidence(&segments,true,2,1,0x1000,16),"executable_segment");
    assert_eq!(segment_evidence(&segments,true,2,1,0x10ff,2),"outside");
    assert_eq!(segment_evidence(&segments,false,2,0,0,0),"import");
    assert_eq!(segment_evidence(&segments,true,6,2,0,4),"special");
    assert_eq!(symbol_hint(b"_ZN6cohtml3dom10TouchEventE").1,"ui");
    assert_eq!(symbol_hint(b"_ZN6dcsctp5ChunkE").1,"transport");
}
fn add_class(r:&mut Report, name:&[u8]){
    let (key,flag)=if let Some(key)=name.strip_prefix(b"_ZTV"){(key,1)}
        else if let Some(key)=name.strip_prefix(b"_ZTI"){(key,2)}else{return;};
    if key.is_empty() || key.len()>4096 || !key.iter().all(|c|c.is_ascii_alphanumeric()||*c==b'_'){return;}
    let key=std::str::from_utf8(key).unwrap();
    if let Some(bits)=r.class_candidates.get_mut(key){*bits|=flag;}
    else if r.class_candidates.len()<8192 {r.class_candidates.insert(key.to_owned(),flag);}
    else {r.class_catalog_truncated=true;}
}
// Classify only the first length-prefixed Itanium component. Do not guess from substrings.
fn classify(key:&str)->(&'static str,&'static str){
    let Some(s)=key.strip_prefix('N') else{return ("unknown","unknown")};
    let n=s.bytes().take_while(u8::is_ascii_digit).count();
    let Some(size)=s[..n].parse::<usize>().ok() else{return ("unknown","unknown")};
    match s[n..].get(..size){
        Some("cohtml")=>("cohtml","ui"),
        Some("renoir")=>("renoir","graphics"),
        Some("webrtc")=>("webrtc","communications"),
        Some("dcsctp")=>("dcsctp","transport"),
        Some("v8")=>("v8","javascript"),
        Some("v8_inspector")=>("v8_inspector","javascript"),
        Some("leveldb")=>("leveldb","storage"),
        Some("xbox")=>("xbox","services"),
        _=>("unknown","unknown")
    }
}
#[test]
fn avoids_chunk_and_player_false_positives(){
    assert_eq!(classify("N6dcsctp5ChunkE").1,"transport");
    assert_eq!(classify("N2v88internal13ChunkedStreamItEE").1,"javascript");
    assert_eq!(classify("N6cohtml3dom10TouchEventE").1,"ui");
    for key in ["21XblMultiplayerSession","N99999999999999999999999x","N6coht","N3abc6cohtmlE"]{
        assert_eq!(classify(key).1,"unknown");
    }
}
pub fn write_class_catalog(path:impl AsRef<Path>, expected:&str, output:impl AsRef<Path>)->io::Result<()>{
    use std::io::{BufWriter, Write};
    let r=inspect_classes(path)?;
    if expected.is_empty()||r.machine!=183||r.build_id.as_deref()!=Some(expected){return Err(invalid());}
    // Do not replace existing files or follow an existing output symlink.
    let file=std::fs::OpenOptions::new().write(true).create_new(true).open(output)?;
    let mut w=BufWriter::new(file);
    writeln!(w,"# Build ID: {expected}; candidateCount={}; truncated={}",r.class_candidates.len(),r.class_catalog_truncated)?;
    writeln!(w,"# RTTI/vtable evidence only; not class layouts or callable interfaces")?;
    writeln!(w,"itanium_type_encoding\tvtable\ttypeinfo\troot\tsubsystem_hint")?;
    for (name,bits) in r.class_candidates {let (root,hint)=classify(&name);writeln!(w,"{name}\t{}\t{}\t{root}\t{hint}",bits&1!=0,bits&2!=0)?;}
    w.flush()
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
    #[test] fn catalog_combines_rtti_and_vtables() {
        let mut r=Report{machine:183,build_id:None,dynamic_symbols:0,defined_functions:0,defined_objects:0,vtables:0,typeinfo:0,load_segments:vec![],matches:vec![],class_candidates:BTreeMap::new(),class_catalog_truncated:false};
        add_class(&mut r,b"_ZTV5Actor"); add_class(&mut r,b"_ZTI5Actor");
        add_class(&mut r,b"_ZTV7Example"); add_class(&mut r,b"_ZTVbad\n");
        assert_eq!(r.class_candidates.get("5Actor"),Some(&3));
        assert_eq!(r.class_candidates.get("7Example"),Some(&1));
        assert_eq!(r.class_candidates.len(),2);
    }
    #[test] fn inspect_host_elf() {
        #[cfg(target_os="linux")]
        { let r=inspect(std::env::current_exe().unwrap(),None).unwrap(); assert!(!r.load_segments.is_empty()); }
    }
}
