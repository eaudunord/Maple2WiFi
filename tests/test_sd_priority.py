"""Run the production lookup with deterministic network and SD adapters."""
from pathlib import Path
import subprocess
import tempfile

fw = Path(__file__).resolve().parents[1] / 'firmware'
src = (fw / 'feed_https.h').read_text()
lookup = src[src.index('static int disc_sd_checked;'):].split('#endif')[0]
fixture = r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "sources.h"
enum { DISC_PATCH=3, DISC_INDEX };
static struct {int job;} gh,fetch;
#define running job
static struct {unsigned started;} updater;
static int card_present=1,reads,hit=1,disc_status,disc_index,current,selected_source;
static unsigned disc_deadline,now;
static uint8_t banks[2][128],package_id[32];
static const char *disc_provider,*disc_label;
static unsigned sys_now(void){return now;}
static unsigned little(void *p){return 128;}
static int sd_compatible(void){return 1;}
static int package_shape(void *p,unsigned n){return hit;}
static int sd_package(void *id,void *p){reads++;return 1;}
static void feed_begin(int j,bool auto_mode){gh.job=j;}
static void feed_end(const char *s){gh.job=0;disc_status=-1;}
static void rule_finish(unsigned n){}
''' + lookup + r'''
int main(void){
 char limited[]="4|0;!11|Patches|http://lab/|;!63|@||;1|@sd||;";
 char denied[]="4|0;!13|Lab|http://lab/|;1|@||;1|@sd||;";
 assert(!sources_parse(&sources,denied));
 assert(sources_parse(&sources,limited));
 assert(next_source(0,0)==0 && next_source(1,0)==-1 && next_source(0,1)==1);
 source_defaults();assert(sd_position()==1 && !sources.sd_disabled);
 char cfg[]="4|0;1|@||;1|@sd||;1|Lab|http://lab/|;";
 char off[]="4|1;0|@sd||;1|@||;";
 char first[]="4|1;1|@sd||;1|@||;";
 char dup[]="4|0;1|@sd||;1|@||;1|@sd||;";
 char missing[]="4|0;1|@||;";
 assert(!sources_parse(&sources,dup) && !sources_parse(&sources,missing));
 assert(sources_parse(&sources,cfg) && sd_position()==1);
 assert(package_lookup(1,1)==-1 && selected_source==0 && !reads);
 gh.job=0;disc_status=1;assert(package_lookup(1,0)==1 && !reads);
 assert(package_lookup(1,1)==-1);feed_end("miss");
 assert(package_lookup(1,0)==1 && reads==1 && !strcmp(disc_label,"sd"));
 hit=0;assert(package_lookup(1,1)==-1);feed_end("miss");
 assert(package_lookup(1,0)==-1 && selected_source==1 && reads==2);
 feed_end("miss");assert(!package_lookup(1,0) && reads==2);
 hit=1;assert(package_lookup(0,1)==1 && reads==3);
 assert(sources_parse(&sources,off) && sources.sd_log && sources.sd_disabled);
 assert(!package_lookup(0,1) && reads==3);
 assert(package_lookup(1,1)==-1);now=4500;assert(!package_lookup(1,0) && reads==3);
 now=0;assert(sources_parse(&sources,first));
 assert(package_lookup(1,1)==1 && reads==4 && !gh.job);
 card_present=0;assert(package_lookup(1,1)==-1 && reads==4);
 return 0;
}
'''
if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp)
        (path/'check.c').write_text(fixture)
        subprocess.run(['gcc', '-I', str(fw), 'check.c', '-o', 'check.exe'], cwd=tmp, check=True)
        subprocess.run([str(path/'check.exe')], check=True)
        print('SD priority, offline, disabled, missing card and timeout checks passed')
