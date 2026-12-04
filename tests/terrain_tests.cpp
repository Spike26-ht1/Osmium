#include "terrain_policy.h"
#include "osmium/terrain_mesh.h"
#include <iostream>
using namespace osmium;
#define CHECK(x) do { if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;} } while(0)
int main(){
    const uint8_t bytes[]={1,2,3,4,5,6,7,8,1,9,3,4};
    const int unique[]={5,-1,7,8},twice[]={1,-1,3,4},absent[]={9,9,9,9},wild[]={-1,-1};
    auto a=terrain::find_matches(bytes,unique);CHECK(a.count==1&&a.offset==4);
    CHECK(terrain::find_matches(bytes,twice).count==2);
    CHECK(terrain::find_matches(bytes,absent).count==0);
    CHECK(terrain::find_matches(bytes,wild).count==0);
    CHECK(terrain::effective_transparency(true,false,true,false,true));
    CHECK(!terrain::effective_transparency(true,false,true,true,true));
    CHECK(terrain::effective_transparency(true,true,true,true,true));
    CHECK(terrain::effective_transparency(true,false,true,true,false));
    CHECK(terrain::effective_transparency(true,false,false,true,true));
    CHECK(!terrain::effective_transparency(false,false,true,false,true));
    mesh::Snapshot cells;cells.fill(mesh::Cell::Air);
    for(int z=1;z<=16;++z)for(int y=1;y<=16;++y)for(int x=1;x<=16;++x)cells[mesh::at(x,y,z)]=mesh::Cell::FullOpaque;
    auto dense=mesh::plan(cells);CHECK(dense.candidates==24576&&dense.candidates-dense.hidden==1536);
    for(int z=1;z<=16;++z)for(int y=1;y<=16;++y)cells[mesh::at(17,y,z)]=mesh::Cell::FullOpaque;
    auto border=mesh::plan(cells);CHECK(border.candidates-border.hidden==1280);
    cells.fill(mesh::Cell::Unknown);cells[mesh::at(1,1,1)]=mesh::Cell::FullLeaf;cells[mesh::at(2,1,1)]=mesh::Cell::FullLeaf;
    auto strict=mesh::plan(cells),fast=mesh::plan(cells,true);CHECK(strict.hidden==0&&fast.hidden==2);
    CHECK(strict.masks[mesh::interior(0,0,0)]==63);
    CHECK(fast.masks[mesh::interior(0,0,0)]==61);
    cells[mesh::at(2,1,1)]=mesh::Cell::Other;CHECK(mesh::plan(cells,true).hidden==0);
}
