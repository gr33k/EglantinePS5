#include "nup_after.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
using namespace nup_after;
using namespace std;
namespace fs=std::filesystem;
static string get(const string& p){ifstream f(p);return {istreambuf_iterator<char>(f),{}};}
static void put(const string& p,const string& b){ofstream f(p);f<<b;assert(f);}
int main(){
    assert(emuhub_direct_nup::path_ok("/mnt/ext1/eglantineps5/roms/A.nup"));
    assert(emuhub_direct_nup::path_ok("/mnt/usb0/eglantineps5/roms/A.nup"));
    assert(emuhub_direct_nup::path_ok("/data/eglantineps5/roms/A.nup"));
    const string id="12345678-abcd-4123-8745-123456789012";
    for(int i=0;i<29;i++){
        fs::create_directory(to_string(i));fs::current_path(to_string(i));
        fs::create_directories(config);fs::create_directories(root);
        string rom=string(root)+"/A.nup",payload=id+"\n"+rom+"\n4\n";
        string ok=string(config)+"/nup-after-"+id+".ok";
        put(rom,"test");put(arm,payload);
        vector<string> args={"provider","--rom",rom,"--exit-after-game","--nup-after",id};
        auto alias=[](string p){fs::rename(p,p+".real");fs::create_symlink(fs::absolute(p+".real"),p);};
        if(i==1)fs::remove(arm);
        if(i==2)put(arm,payload+"x");
        if(i==3)args[5][9]='A';
        if(i==4)args.resize(4);
        if(i==5)args.push_back("--rom");
        if(i==6)put(arm,id+"\n"+rom+"\n04\n");
        if(i==7)alias(arm);
        if(i==8)alias(rom);
        if(i==9)alias(root);
        if(i==10)put(ok,"preexisting");
        if(i==11)fs::last_write_time(arm,fs::file_time_type::clock::now()-chrono::hours(1));
        if(i==12)fs::create_hard_link(arm,"other");
        if(i==13)args[5][0]='f';
        if(i==14)args[2]=rom="/mnt/usb0/eglantineps5/roms/A.nup";
        if(i==28)alias(config);
        FD g;g.fd=::open((i==14?string(root)+"/A.nup":rom).c_str(),O_RDONLY);
        Stat s{};assert(g.stat(s));
        vector<char*> argv;for(auto& a:args)argv.push_back(a.data());
        auto start=[&](Proof& p){p.capture(argv.size(),argv.data(),rom,g.fd,s);};
        Proof p;start(p);
        if((i>=1&&i<=14)||i==28){assert(!p.armed);fs::current_path("..");continue;}
        assert(p.armed);
        Proof second;start(second);assert(!second.armed);
        if(i==15)put(rom,"longer");
        if(i==16){fs::rename(rom,"old");put(rom,"test");}
        if(i==17){fs::rename(arm,"old");put(arm,payload);}
        if(i==18)put(arm,"other");
        if(i==19)alias(rom);
        if(i==20)alias(arm);
        if(i==21)fs::create_symlink(fs::absolute(rom),ok);
        if(i==22)fs::last_write_time(rom,fs::file_time_type::clock::now()-chrono::hours(1));
        p.confirm(i!=23,100,i==24?101:102);
        p.shutdown(i!=25);
        p.finish(i!=26);
        p.publish(g.fd);
        if(i==0||i==27){
            assert(p.issued&&get(ok)==payload&&get(arm)==payload&&get(rom)=="test");
            if(i==27){fs::rename(ok,"old");put(ok,"replacement");}
            p.revoke();
            assert(i==27?get(ok)=="replacement":!fs::exists(ok));
            p.publish(g.fd);assert(!p.issued);
            Proof again;start(again);assert(!again.armed);
        }else{assert(!p.issued); if(i!=21) assert(!fs::exists(ok));}
        fs::current_path("..");
    }
    cout<<"PASS 29 isolated receipt cases including replay, mutation, no ticket, shutdown, symlink and launch failure\n";
}
