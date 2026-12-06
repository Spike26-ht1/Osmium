#include "renderer/gles_backend.h"
#include <iostream>
int main(){auto r=osmium::renderer::run_lab(false);std::cout<<"Osmium GLES lab result="<<r.result<<" faces="<<r.faces<<" vertices="<<r.vertices<<" indices="<<r.indices<<" draws="<<r.draws<<" colored_pixels="<<r.pixels<<" buffer_bytes="<<r.gpu_bytes<<'\n';return r.result==1&&r.vertices==24&&r.indices==36&&r.draws==1?0:1;}
