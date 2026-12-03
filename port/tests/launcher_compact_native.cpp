#include "gevr_launcher_ui.h"
#include "imgui/imgui_internal.h"
#include "net_match.h"
#include "net_rules.h"
#include "vr_friends.h"
#include "gevr_add_friend_ui.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
static ImVec4 gold(1, .84f, .47f, 1);
static int VrMpScenario, VrHordeStage = 24, VrHordeStartWave = 50;
static int VrMpMode;
static int VrMpLobby = 1;   /* the Lobby rule's default: the Host page's longer text */
static int VrMpStage=34,VrMpVisibility=1,VrMpWeaponSet=4;
static int VrMpVrOnly;   /* the host's "VR players only" */
static int VrCampaign;   /* GoldenEye: every mode offered (a hack campaign offers co-op only) */
static char VrCampaignMod[64];   /* no mod campaign ("" none; one offers co-op only too) */
#define GEVR_CAMPAIGN_GE 0
static int VrMovementSpeed, VrMpMovementSpeed, VrSmoothTurnSpeed=120;
static int VrNoKnockback=1, VrNoHitstun=1, VrDamageFlash=1, VrCoopFastReinforcements;
static unsigned long long VrMpFavStages;
static unsigned VrMpFavSets;
static float VrUseSnapTurn, VrComfortVignette=.5f, vignette=.5f;
static bool vignetteOn=true;
static int turn, online, host;
enum {SCENARIO_YOLT=1, SCENARIO_TLD=2, SCENARIO_MWTGG=3, CFG_MOVEMENT_SPEED, CFG_LOBBY};
#define NET_PHASE_IN_PROGRESS 2
#define GEVR_MAX_PLAYERS 8
#define GEVR_MAX_NAME_LEN 25
#define GEVR_NET_VERSION 25
#define NET_COOP_MAX_PLAYERS 4
#define SMOOTHTURN_MIN 45
#define SMOOTHTURN_MAX 240
#define SMOOTHTURN_STEP 15
struct FixtureConfig {int movement_speed,fun_flags,mode,scenario,bot_difficulty,health=5;};
struct NetMsgLobbyState {
    FixtureConfig config;
    struct {int connected,is_bot,chr_id,team,ready,handicap;char name[GEVR_MAX_NAME_LEN];} slots[8];
};
static NetMsgLobbyState lobby;
static FixtureConfig &config=lobby.config;
static const NetMsgLobbyState *netGetLobbyState(){return &lobby;}
static int netGetConnectedPlayerCount(){return netModePve(VrMpMode)?4:8;}
static int netGetMaxPlayers(){return netGetConnectedPlayerCount();}
static int netGetHostSlot(){return 0;}
static const char *netGetSlotAppVersion(int){return "0.4.16";}
static int netHostCanKickPlayer(int slot){return host && slot>0;}
static int netGetSlotInputClass(int slot){return slot==1?1:0;}   /* the roster's "Plays": slot 1 on a mouse */
static const char *netGetSlotDeviceName(int slot){return slot==1?"PC":"Quest";}   /* the roster's "Device" */
static const char *netGetSlotName(int slot){return lobby.slots[slot].name;}
static void netHostKickPlayer(int){}
/* the roster's Friend column: a code from every third player but none from the next */
static int netGetLocalSlot(){return 0;}
static const char *netGetSlotFriendCode(int slot){return slot%3==2?"":"ABC123";}
/* the roster's Reload: by hand, with the button, and an older build's none in turn; the
 * host's "Hand reload only" on, its note the widest */
#define NET_RELOAD_UNKNOWN 0u
#define NET_RELOAD_BUTTON 1u
#define NET_RELOAD_HAND 2u
static int VrMpHandReloadOnly=1;
static int VrMpAllowSpectators=1;
static int netGetSpectatorCount(){return 1;}
static int netGetSlotReloadMode(int slot){return slot%3==0?NET_RELOAD_HAND:slot%3==1?NET_RELOAD_BUTTON:NET_RELOAD_UNKNOWN;}
static GevrFriendsModel s_friendsModel;
const GevrFriendsModel &gevrFriends(void){return s_friendsModel;}
void gevrFriendsSend(const std::string &){}
std::string gevrFriendCodeText(const std::string &code){return "GE-"+code;}
static bool gevrLobbyHasTeams(const FixtureConfig *c){return c->mode!=NET_MODE_COOP && netScenarioHasTeams(c->scenario);}
static bool netTeamRosterReady(){return false;}
static int netLobbyMinPlayers(){return 2;}
static std::string gevrPingText(int){return "999";}
static bool netIsActive(){return online;}
static bool netIsHost(){return host;}
static int netGetPhase(){return online?NET_PHASE_IN_PROGRESS:0;}
static const char *stageNameById(int levelId){return netStageName(netStageIndexOf((uint8_t)levelId));}
/* the settings table's seven fun rows (gevr_settings.c GEVR_LSEC_MP_FUN) as gevrSettingsSection draws them:
 * a label and its control, the widest choice the hit immunity's */
static void fixtureFunRows() {
    static const char *const labels[]={"DK mode","Paintball","Line mode","No radar","No teleport","Hit immunity","Gun size"};
    const float labelW=ImGui::CalcTextSize("Hit immunity").x+ImGui::GetStyle().CellPadding.x*2+12;
    if(ImGui::BeginTable("##fun-rows",2,ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn(nullptr,ImGuiTableColumnFlags_WidthFixed,labelW);
        ImGui::TableSetupColumn(nullptr,ImGuiTableColumnFlags_WidthStretch);
        for(int i=0;i<7;i++) {
            ImGui::TableNextRow();ImGui::TableNextColumn();ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(labels[i]);
            ImGui::TableNextColumn();ImGui::PushID(i);
            if(i<5){bool on=i%2;ImGui::Checkbox("##on",&on);}
            else {ImGui::SetNextItemWidth(-1);int pick=0;static const char*names[]={"GoldenEye"};ImGui::Combo("##pick",&pick,names,1);}
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}
#define gevrSettingsLive() 0
#define gevrSettingsSection(api, section, where) fixtureFunRows()
static auto netGetMatchConfig(){return &config;}
static void vrSettingsSave(){}
static void gevrHostChoiceChanged(){}
static void gevrNetConfigSet(int field,int value){if(host && field==CFG_MOVEMENT_SPEED)config.movement_speed=VrMpMovementSpeed=value;}
static int netGetHostEqualization(unsigned *cap){*cap=50;return 1;}
static void netSetHostEqualization(bool,unsigned){}
static void netHostEqualizationText(char *out,size_t n){std::snprintf(out,n,"Host delay: 50 ms");}
template <typename Mask> static bool favoriteRow(const char*,int,const char*(*)(int),Mask*,int){return false;}
static void gevrMatchLiveOptions();
/* the Screen tab: the virtual screen, the display rate, SpaceWarp, anti-aliasing and resolution */
static ImVec4 bad(1, .4f, .4f, 1);
static float VrScreenCurve;
static int VrScreenPassthrough, VrSpaceWarp, VrRefreshRate=120, VrEyeMsaa=1;
static int VrMixedReality, VrMrDioramaRoofCut=1, VrMrSpectatorCleanHud=0, VrMrDioramaAimLine=1;
static float VrMrDioramaScale=30.0f, VrMrDioramaRadius=1.15f, VrMrDioramaRoofHeight=2.5f;
static float VrScreenFov=60, VrScreenDistance=3;
static bool beanOn;
#define VR_SCREEN_DISTANCE_MIN 1.0f
#define VR_SCREEN_DISTANCE_MAX 10.0f
#define VR_SCREEN_FOV_MIN 25.0f
#define VR_SCREEN_FOV_MAX 180.0f
static int vr_screen_curve_supported(){return 1;}
static int vr_passthrough_supported(){return 1;}
static int vr_mr_supported(){return 1;}
static const char *vr_mr_blocked_reason(){return nullptr;}
static int vr_spacewarp_supported(){return 1;}
static int vr_spacewarp_setting_on(){return VrSpaceWarp>=0?VrSpaceWarp!=0:beanOn;}
static int vr_eye_msaa_supported(){return 1;}
static void vr_screen_resize(float,float){}
static bool gevrBeanIsEnabled(){return beanOn;}
static int vr_get_supported_refresh_rates(int *rates,int capacity){
    static const int all[]={72,80,90,120};
    if(rates)for(int i=0;i<4&&i<capacity;i++)rates[i]=all[i];
    return 4;
}
/* INSERT_OPTIONS */
static void check(bool yes,const char *msg){if(!yes){std::fprintf(stderr,"FAIL: %s\n",msg);std::exit(1);}}
static void layout(int page) {
    for(int pass=0;pass<3;pass++) {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0,0));ImGui::SetNextWindowSize(ImVec2(1280,960));
        ImGui::Begin("Launcher",nullptr,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoSavedSettings);
        ImGui::Dummy(ImVec2(0,ImGui::GetTextLineHeight()*2.2f+ImGui::GetStyle().ItemSpacing.y));
        ImGui::Separator();ImGui::Button("ROM: ok",ImVec2(-1,0));ImGui::Separator();
        // the launcher's top tab row (gevrLauncherTabRows) above the Multiplayer page
        ImGui::Dummy(ImVec2(0,ImGui::GetFrameHeight()));
        gevrLauncherBeginBody("body");
        ImGui::Dummy(ImVec2(0,ImGui::GetFrameHeight()*2));
        config.mode=VrMpMode;config.scenario=VrMpScenario;
        for(int i=0;i<8;i++) {
            lobby.slots[i].connected=i<netGetMaxPlayers();lobby.slots[i].is_bot=i%2;
            lobby.slots[i].chr_id=i;std::snprintf(lobby.slots[i].name,GEVR_MAX_NAME_LEN,"abcdefghijklmnopqrstuvwx");
        }
        if(page==0)gevrHostAdvancedOptions(gold);   // the Host page's Advanced tab
        else if(page==4)gevrHostLobbyOptions(gold,false,"");   // the Host page's Game tab before hosting
        else gevrHostLobbyOptions(gold,true,"TBGKYV43");
        if(pass==2) {
            auto *w=ImGui::GetCurrentWindow();
            if(w->DC.CursorMaxPos.y>w->ClipRect.Max.y) std::fprintf(stderr,"page=%d mode=%d scenario=%d stage=%d content=%f limit=%f\n",page,VrMpMode,VrMpScenario,VrMpStage,w->DC.CursorMaxPos.y,w->ClipRect.Max.y);
            check(w->DC.CursorMaxPos.y<=w->ClipRect.Max.y,"production tab fits vertically without scrolling");
            check(w->DC.CursorMaxPos.x<=w->ClipRect.Max.x,"production tab fits horizontally");
        }
        ImGui::EndChild();ImGui::End();ImGui::Render();
    }
}
static ImVec2 resetButton;
static void speedFrame(bool hostPage) {
    ImGui::NewFrame();ImGui::SetNextWindowPos(ImVec2(0,0));ImGui::SetNextWindowSize(ImVec2(1280,960));
    ImGui::Begin("Reset test",nullptr,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoSavedSettings);
    gevrMovementSpeedOptions(hostPage);
    resetButton=ImRect(ImGui::GetItemRectMin(),ImGui::GetItemRectMax()).GetCenter();
    ImGui::End();ImGui::Render();
}
static void resetCheck(bool hostPage) {
    VrMovementSpeed=NET_MOVE_50;VrMpMovementSpeed=NET_MOVE_200;config.movement_speed=NET_MOVE_175;
    speedFrame(hostPage);speedFrame(hostPage);
    auto &io=ImGui::GetIO();io.AddMousePosEvent(resetButton.x,resetButton.y);speedFrame(hostPage);
    io.AddMouseButtonEvent(0,true);speedFrame(hostPage);io.AddMouseButtonEvent(0,false);speedFrame(hostPage);
    if(online) {
        check(config.movement_speed==(host?NET_MOVE_NORMAL:NET_MOVE_175),"only host can reset live multiplayer speed");
        check(VrMovementSpeed==NET_MOVE_50,"multiplayer reset preserves solo speed");
    } else {
        check(VrMovementSpeed==(hostPage?NET_MOVE_50:NET_MOVE_NORMAL),"solo reset restores 100% independently");
        check(VrMpMovementSpeed==(hostPage?NET_MOVE_NORMAL:NET_MOVE_200),"host preference reset restores 100% independently");
    }
    io.AddMousePosEvent(-1000,-1000);speedFrame(hostPage);
}
int main() {
    ImGui::CreateContext();auto &io=ImGui::GetIO();io.DisplaySize=ImVec2(1280,960);
    io.DeltaTime=1.f/72;io.IniFilename=nullptr;io.LogFilename=nullptr;
    io.FontGlobalScale=2.2f;ImGui::GetStyle().ScaleAllSizes(2.2f);
    unsigned char *pixels;int w,h;io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);
    for(online=0;online<2;online++)for(host=0;host<2;host++) {
        for(VrMpMode=0;VrMpMode<3;VrMpMode++)layout(0);
        resetCheck(false);resetCheck(true);
    }
    /* the Game tab, before hosting and hosting, every mode and scenario (the last match's line), the
     * longest stage name and the longest Horde map, VR only and hand reload only beside the count */
    online=host=1;
    for(VrMpMode=0;VrMpMode<3;VrMpMode++)for(VrMpScenario=0;VrMpScenario<10;VrMpScenario++)
        for(int set: {4,NET_WEAPON_SET_CUSTOM}) for(VrMpVrOnly=0;VrMpVrOnly<2;VrMpVrOnly++) {VrMpWeaponSet=set;layout(3);layout(4);}
    VrMpVrOnly=0;
    for(int i=0;i<netStageCount();i++){VrMpStage=netStage(i)->level_id;VrMpMode=0;layout(4);}
    for(int i=0;i<netHordeStageCount();i++){VrHordeStage=netStage(i)->level_id;VrMpMode=NET_MODE_HORDE;layout(4);}
    // a long tooltip wraps and stays on the screen, wherever it is hovered
    for(float x:{20.0f,640.0f,1260.0f}) {
        io.AddMousePosEvent(x,480);
        for(int pass=0;pass<3;pass++) {
            ImGui::NewFrame();
            gevrTooltip("Supersampling: the game draws each eye at this multiple of the size the headset recommends "
                        "and the headset scales it down, which is sharper. 1.5x draws 2.25 times the pixels, at that "
                        "GPU cost. It multiplies a Quest Games Optimizer or SideQuest resolution. Takes effect the "
                        "next time the game starts.");
            ImGui::EndFrame();
        }
        ImGuiWindow *tip=nullptr;
        for(ImGuiWindow *w:ImGui::GetCurrentContext()->Windows)
            if(w->Flags&ImGuiWindowFlags_Tooltip)tip=w;
        check(tip!=nullptr,"the tooltip is drawn");
        check(tip->Pos.x>=0 && tip->Pos.x+tip->Size.x<=1280,"a long tooltip fits the launcher's width");
        check(tip->Pos.y>=0 && tip->Pos.y+tip->Size.y<=960,"a long tooltip fits the launcher's height");
    }
    ImGui::DestroyContext();
    std::puts("PASS: production Host page (Game before and while hosting, every mode, scenario and stage; Advanced) fits at Quest font size; solo/host Reset and client restrictions; long tooltips wrap on screen");
}
