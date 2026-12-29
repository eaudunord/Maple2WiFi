#pragma once
// Never send a disc ID to DCNow. These keys identify the actual loaded
// package locally. A NULL hostname suppresses an ambiguous identification.
typedef struct {const char *disc,*hostname;} dc_game;
static const dc_game dc_games[]={
    {"10ba071256df1581",NULL}, // UT shares StarLancer's master.gamespy.com
    {"759aee7c30a7bbe9","master.gamespy.com"},
    {"e2972c0101f080bc","master.quake3arena.com"},
    {"bb9f7dbeda59e0ed","master.4x4evolution.com"},
    {"921577371bd6be61","authorize.vc-ooga.games.sega.net"},
    {"a7bf16ab5fafd3b4","AUTHORIZE.VC-NBA2K2.GAMES.SEGA.NET"},
    {"272c55db53988448","AUTHORIZE.VC-NFL2K2.GAMES.SEGA.NET"},
    {"c8438a5c79cd4a49","master.worms.dream-key.com"}
};
static const dc_game *dc_match(const char *disc){
    for(unsigned i=0;i<sizeof dc_games/sizeof *dc_games;i++)
        if(!strcmp(dc_games[i].disc,disc))return &dc_games[i];
    return NULL;
}
static const dc_game *dc_package(unsigned session){
#ifdef M2W_UPDATE
    if(session && package_state==PKG_READY && package_progress==2 &&
       build_report.source && build_report.prior!=session)return dc_match(build_report.disc);
#elif defined(DCNOW_HOST_TEST)
    if(session && test_disc)return dc_match(test_disc);
#endif
    return NULL;
}
