use std::{env,process::ExitCode};
fn run()->Result<(),Box<dyn std::error::Error>>{
 let args:Vec<String>=env::args().skip(1).collect();
 match args.as_slice(){
  [cmd,path] if cmd=="inspect"=>println!("{:#?}",vita_api::elf::inspect(path,None)?),
  [cmd,path,filter] if cmd=="inspect"=>println!("{:#?}",vita_api::elf::inspect(path,Some(filter))?),
  [cmd,path,expected] if cmd=="verify"=>{
   let r=vita_api::elf::inspect(path,None)?;
   if r.machine!=183 || r.build_id.as_deref()!=Some(expected.as_str()){return Err("build ID or ARM64 mismatch; do not enable version-specific hooks".into());}
   println!("ARM64 build ID matched; native ABI still requires independent verification");
  },
  [cmd,path,expected,output] if cmd=="symbols"=>{
    vita_api::elf::write_symbol_catalog(path,expected,output)?;
    println!("ELF symbol catalog generated");
  },
  [cmd,path,expected,output] if cmd=="classes"=>{
    vita_api::elf::write_class_catalog(path,expected,output)?;
    println!("Catalog generated; RTTI/vtable candidates only");
  },
  [cmd,path] if cmd=="audit-log"=>println!("{:#?}",vita_api::audit::parse(&std::fs::read_to_string(path)?)),
  [cmd] if cmd=="memory"=>println!("{:#?}",vita_api::runtime::vita_memory_snapshot()),
  _=>return Err("Usage: vita inspect ELF [symbol-filter] | verify ELF BUILD_ID | symbols ELF BUILD_ID OUTPUT | classes ELF BUILD_ID OUTPUT | audit-log LOG | memory".into())
 }
 Ok(())
}
fn main()->ExitCode{match run(){Ok(())=>ExitCode::SUCCESS,Err(e)=>{eprintln!("vita: {e}");ExitCode::FAILURE}}}
