"""Generate two local test translation units without modifying Flycast sources."""
from pathlib import Path
import argparse

INSTRUMENT = r'''
#include "hw/sh4/sh4_if.h"
#include <cstdio>
#include <cstdlib>
extern u32 FrameCount;
namespace {
struct MapleAudit {
    FILE *fp = nullptr;
    unsigned vb=0, begin=0, active=0, count=0, delay=0, pending=0;
    unsigned commands=0, pads=0, blocks=0, reads=0, masked=0, readpc=0;
    unsigned width=18, warm=15;
    bool control=false;
    u64 started=0;
    void init() {
        const char *path=std::getenv("M2W_DMA_LOG");
        if (!path || !*path || fp) return;
        fp=std::fopen(path,"w");
        if (!fp) return;
        if (auto p=std::getenv("M2W_DMA_CONTROL")) control=std::atoi(p)==1;
        if (auto p=std::getenv("M2W_DMA_WINDOW")) width=std::max(1, std::min(3600, std::atoi(p)));
        if (auto p=std::getenv("M2W_DMA_WARM")) warm=std::max(1, std::min(3600, std::atoi(p)));
        std::fprintf(fp,"event,vblank,cycles,frames,delay_us,pc,commands,pads,blocks,reads,masked,read_pc,expected_cycles,elapsed_cycles\n");
    }
    void event(const char *tag,unsigned expected=0) {
        if (!fp) return;
        auto now=sh4_sched_now64();
        std::fprintf(fp,"%s,%u,%llu,%u,%u,%08x,%u,%u,%u,%u,%u,%08x,%u,%llu\n",tag,vb,
            (unsigned long long)now,FrameCount,delay,Sh4cntx.pc,commands,pads,blocks,reads,
            masked,readpc,expected,(unsigned long long)(pending ? now-started : 0));
    }
    void blank() {
        if (!fp) return;
        ++vb;
        if (count) ++active;
        count=0;
        if (!begin && active>=warm) begin=vb;
        static constexpr unsigned steps[]={0,250,1000,1800,3300,4400,6000,8000,0};
        unsigned index=begin ? (vb-begin)/width : 0;
        if (begin && vb==begin) event("start");
        delay=index<9 && !control ? steps[index] : 0;
        event("vb");
        if (index>=9) {
            event("end");
            std::fclose(fp); fp=nullptr; delay=0;
        } else std::fflush(fp);
    }
    void submit() {
        if (!fp) return;
        if (pending) event("overlap");
        commands=pads=blocks=reads=masked=readpc=0;
        ++count;
        started=sh4_sched_now64();
        pending=1;
    }
} audit;
}
void m2w_busy_read() {
    if (!audit.fp || !audit.pending) return;
    ++audit.reads;
    if (Sh4cntx.sr.IMASK==15 || Sh4cntx.sr.BL) ++audit.masked;
    audit.readpc=Sh4cntx.pc;
}
'''

def generate(root, out):
    def replace(text, old, new):
        if text.count(old)!=1:
            raise ValueError("Unexpected Flycast source near "+old)
        return text.replace(old,new)
    hw=root/"core/hw"
    m=(hw/"maple/maple_if.cpp").read_text(encoding="utf-8")
    s=(hw/"holly/sb.cpp").read_text(encoding="utf-8")
    m=replace(m,"#include <memory>","#include <memory>\n"+INSTRUMENT)
    for mark, add in [
        ("void maple_vblank()\n{","audit.blank();"),
        ("maple_schid = sh4_sched_register(0, maple_schd);","audit.init();"),
        ("verify(SB_MDST & 1);","audit.submit();"),
        ("const u32 command = frame_header & 0xFF;",
         "if (audit.fp) { ++audit.commands; audit.pads+=command==9; audit.blocks+=command==11 || command==12; }"),
        ("static int maple_schd(int tag, int cycles, int jitter, void *arg)\n{",
         'if (audit.fp) { audit.event((SB_MDEN & 1) ? "done" : "abort"); audit.pending=0; }')]:
        m=replace(m,mark,mark+"\n\t"+add)
    call="sh4_sched_request(maple_schid, cycles);"
    m=replace(m,call,'if (audit.fp) { cycles+=audit.delay*(SH4_MAIN_CLOCK/1000000); audit.event("submit",cycles); }\n\t\t'+call)
    mark="u32 rv = hollyRegs.read<u32>(addr);"
    s=replace(s,mark,mark+'\n\tif ((addr & 0xffffff)==SB_MDST_addr && (rv & 1)) { extern void m2w_busy_read(); m2w_busy_read(); }')
    if out.resolve() in {(hw/"maple").resolve(), (hw/"holly").resolve()}:
        raise ValueError("Keep the test sources separate")
    out.mkdir(parents=True,exist_ok=True)
    for name,text in (("maple_if",m),("sb",s)):
        (out/(name+".cpp")).write_text(text,encoding="utf-8")

if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("source",type=Path)
    ap.add_argument("output",type=Path)
    args=ap.parse_args()
    generate(args.source,args.output)
