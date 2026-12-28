//! Summarize actual Osmium diagnostic records without interpreting unknown hooks as successful.
use std::collections::BTreeMap;
#[derive(Debug,Default)]
pub struct Audit {pub hooks:BTreeMap<String,bool>,pub samples:u32,pub final_fields:BTreeMap<String,String>}
pub fn parse(log:&str)->Audit{
    let mut a=Audit::default();
    for line in log.lines(){
        let fields:BTreeMap<_,_>=line.split_whitespace().filter_map(|s|s.split_once('=')).collect();
        if line.starts_with("hook="){
            if let (Some(name),Some(installed))=(fields.get("hook"),fields.get("installed")){
                if *installed=="0"||*installed=="1"{a.hooks.insert((*name).to_owned(),*installed=="1");}
            }
        }else if line.starts_with("swaps="){
            a.samples+=1;a.final_fields=fields.into_iter().map(|(k,v)|(k.to_owned(),v.to_owned())).collect();
        }
    }
    a
}
#[cfg(test)] mod tests{use super::*;
 #[test] fn unavailable_stays_unavailable(){
  let a=parse("hook=eglSwapBuffers installed=1\nhook=x installed=0\nswaps=0 culler_build_match=0\nswaps=7 culler_build_match=0\n");
  assert_eq!(a.hooks.get("x"),Some(&false)); assert_eq!(a.samples,2);assert_eq!(a.final_fields.get("swaps").unwrap(),"7");
 }
}
