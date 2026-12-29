/* In-game ImGui surface. Reuses the launcher's style, input and XR quad, and
 * its layout: a 1280 x 960 window with the Friends side panel to its right
 * (gevr_friends_ui.h gevrFriendsSidePanel, the launcher's own). Online, one
 * screen: the match's (gevr_pause_widgets.h), on Match for a tap of Menu and
 * on Settings for a hold. Solo, a hold opens the panel (gevr_panel_ui.h),
 * the same sections without the match's tabs; a tap opens GoldenEye's watch. */
#if defined(ANDROID) || defined(GEVR_PCVR) || defined(GEVR_FLAT)   /* the headset, a phone, a PC window */
#include "gevr_pause_widgets.h"
#include "gevr_panel_ui.h"
#include "gevr_friends_ui.h"
#include "gevr_achievements_ui.h"   /* the panel's Achievements page */
#ifdef GEVR_FLAT
#include "gevr_keybinds_ui.h"
#endif
#include "gevr_resume.h"   /* a match left: the Online folder */
#include "gevr_online.h"   /* gevrInviteLink: what the header's code copies */
extern "C" void inputCopyText(const char *text);   /* port/src/input.c: the clipboard (the browser's on the web) */
#include "imgui/imgui_impl_opengl3.h"
#include "gevr_logo.h"
#include "vr_screen.h"
#include "vr_log.h"
#if defined(ANDROID) || defined(GEVR_GLES)   // GLES 3: Android, iOS (ANGLE)
#include <GLES3/gl3.h>
#else
#include "../fast3d/glad/glad.h"
#endif
#include <SDL.h>
#include <cmath>
#include <vector>
#include "net_core.h"
#include "net_game.h"
#include "net_coop.h"
#include "net_voice.h"   /* Mute everyone */
#include "net_horde.h"
extern "C" {
void gevrRestartToTitle(void);int bossGetStageNum(void);
int gevrPanelIsOpen(void);                       /* input.c: hold Menu */
int lvlGetSelectedDifficulty(void);
}
extern int VrCampaign;
extern "C" int gevrCampaignCoopOk(int campaign);   /* gevr_romload.c: gevr_romlayout.h gevrCampaignCoop */
extern "C" const char *gevrCoopStageLabel(unsigned char stage);   /* front.c: a hack's missions by its names */
#ifdef GEVR_FLAT
extern "C" int flatTouchSeenAny(void);     // flat_touch.cpp: a finger has touched the screen
extern "C" void flatTouchEditBegin(void);  // the touch layout editor, over the paused game
extern "C" int inputIsBindingCapture(void);
void flatLauncherDrawPointer(void);        // flat_launcher.cpp: a pad's crosshair
#endif
extern "C" void gevrCharSelOpen(int slot, int dropin);   // mpmenu.c: the Select Character panel in the view (stereo: the HUD)
extern "C" void gevrStageSelOpen(int slot, int vote);     // mpmenu.c: the Select Stage photo grid in the view (stereo: the HUD)
extern "C" void gevrHandicapOpen(int slot);               // mpmenu.c: the Handicap screen (everyone's health) in the view (stereo: the HUD)
extern "C" void gevrTeamSelOpen(int slot);                // mpmenu.c: the Teams screen in the view (stereo: the HUD)
extern "C" void gevrMpOptionsFromPause(int slot);         // mpmenu.c: the Multiplayer Options folder in the view (stereo: the HUD)
extern "C" int gevrMpOptionsAvailable(int slot);
extern "C" int gevrInMatchLobby(void);                    // mpmenu.c: the pre-match lobby, its pages the folder's (gevr_lobby.inc.h)
extern "C" int gevrOnlineFolderIsOpen(void);              // gevr_online.c: online, a co-op party's Hosting page
// vr_menus.cpp: the headset keyboard for text boxes, as in the launcher
void gevrTextInputBegin();void gevrTextInputFeed(ImGuiIO&);void gevrTextInputShow(const ImGuiIO&);void gevrTextInputEnd();
void gevrOptionsDraw(float footerH);   // vr_menus.cpp: Options, the launcher's tabs but Online
extern "C" int gevrSessionNoticePending(void);   // vr_menus.cpp: Your House's safety warning or a photo's file list, asked in a session too
extern "C" int gevrTitleNoticePending(void);   // vr_menus.cpp: a question at the title (a crash report, a newer save...)
extern "C" int gevrTitleNoticeDraw(void);
namespace {
ImGuiContext* context=nullptr;
GLuint texture=0,framebuffer=0,icon=0;
Uint64 last=0;
bool wasOpen=false,wasPanel=false,wasHold=false;
bool popupLastFrame=false;   /* a popup or combo was open in the frame before (B closes only it) */
int returnTab=-1;   /* the tab that opened one of the game's screens: the window comes back on it */
GevrPauseUi ui;
GevrPanelUi panelUi;
GevrFriendsUiState friendsUi;
#ifdef GEVR_FLAT
GevrKeybindUiState keybindUi;
}
void gevrOptionsKeybindFrameEnd();   // vr_menus.cpp: Options' binds pages' capture
namespace {
/* the pause has room for one binds table: the spectator's while watching a match (docs/spectator.md) */
extern "C" int gevrSpecActive(void);
void drawPauseKbm() {
    keybindUi.tables = gevrSpecActive() ? GEVR_KEYBIND_TABLES_SPECTATOR : GEVR_KEYBIND_TABLES_PLAY;
    gevrDrawKbmPage(gevrKeybindLive(), keybindUi, VrCampaign);
}
void drawPauseGamepad() {
    keybindUi.tables = gevrSpecActive() ? GEVR_KEYBIND_TABLES_SPECTATOR : GEVR_KEYBIND_TABLES_PLAY;
    gevrDrawGamepadPage(gevrKeybindLive(), keybindUi, VrCampaign);
}
#endif
// The Friends side panel here: joining leaves the mission (the launcher joins);
// inviting goes into this match's lobby, or at the title hosts a private one for it.
void drawFriends() {
    const char*lobby=netIsActive()?netGetLobbyCode():"";
    GevrFriendsUiContext ctx;
    ctx.canJoin=gevrCampaignCoopOk(VrCampaign);   /* co-op in Goldfinger 64, TND and Mirror Mode too */
    ctx.joinHint="A friend's party plays one campaign: choose theirs in Options > Mods.";
    gevrFriendsPanelInvite(ctx,netIsActive(),lobby,netGetLivePlayerCount()>=netGetMaxPlayers(),
                           bossGetStageNum()==90 /* LEVELID_TITLE */,gevrOnlineAvailable()!=0);
    ctx.lobby=lobby;ctx.netVersion=GEVR_NET_VERSION;ctx.message=gevrFriendsFreshMessage();
    ctx.canRename=!netIsActive();
    gevrFriendsSidePanel(friendsUi,ctx,ImVec4(.88f,.69f,.25f,1),ImVec4(.5f,.9f,.5f,1),ImVec4(.95f,.5f,.4f,1));
}
/* the pre-match lobby or a co-op party's: pages of the folder, with their own way out */
bool inLobby() { return gevrInMatchLobby()||gevrOnlineFolderIsOpen(); }
/* what the friends list says of a match slot's player (GEVR_RELATION_*); requestId their request's */
int friendRelation(int slot,std::string*requestId=nullptr) {
    const char*code=netGetSlotFriendCode(slot);
    return gevrNetSlotIsLocalHuman(slot)?GEVR_RELATION_SELF:gevrFriendRelation(gevrFriends(),code?code:"",requestId);
}
// A join asked for in the sidebar: confirmed, it leaves for the launcher, which joins.
bool confirmJoin() {
    if(!gevrFriendsJoinPending())return false;
    if(!ImGui::IsPopupOpen("Join friend?"))ImGui::OpenPopup("Join friend?");
    bool leave=false;
    if(ImGui::BeginPopupModal("Join friend?",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(netIsActive()?"Leave this match for your friend's lobby?":"Leave this mission for your friend's lobby?");
        if(!netIsActive())ImGui::TextDisabled("This mission will not be saved.");
        if(ImGui::Button("Cancel",ImVec2(220,52))){gevrFriendsTakeJoin();ImGui::CloseCurrentPopup();}
        ImGui::SameLine();
        if(ImGui::Button("Join",ImVec2(220,52))){leave=gevrFriendsSavePendingJoin(gevrFriendsJoinCode());ImGui::CloseCurrentPopup();}
        ImGui::EndPopup();
    }
    return leave;
}
/* a match left for the Online folder, a mission for the title (gevr_resume.h) */
void leaveGame() {
    gevrNativePauseResume();
    if(netIsActive())gevrLeaveMatch();else gevrRestartToTitle();
}
/* a friend's lobby: the join saved (gevrFriendsSavePendingJoin), the new run's Online folder makes it */
void leaveForFriend() {
    gevrNativePauseResume();
    if(netIsActive())gevrLeaveMatch();else gevrRestartTo(GEVR_RESUME_ONLINE);
}
void initialize() {
    context=ImGui::CreateContext();auto&io=ImGui::GetIO();io.IniFilename=nullptr;
    io.ConfigFlags|=ImGuiConfigFlags_NavEnableGamepad;io.BackendFlags|=ImGuiBackendFlags_HasGamepad;
    io.DisplaySize=ImVec2((float)gevrSurfaceCanvasW(),(float)kGevrSurfaceH);io.FontGlobalScale=2.2f;
    ImGui::StyleColorsDark();ImGui::GetStyle().ScaleAllSizes(2.2f);ImGui::GetStyle().WindowRounding=0;
#if defined(ANDROID) || defined(GEVR_GLES)
    ImGui_ImplOpenGL3_Init("#version 300 es");
#else
    ImGui_ImplOpenGL3_Init("#version 330");   /* a PC window: desktop GL */
#endif
    glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,kGevrSurfaceW+kGevrSidebarW,kGevrSurfaceH,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glGenFramebuffers(1,&framebuffer);glBindFramebuffer(GL_FRAMEBUFFER,framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,texture,0);
    if(const unsigned char*px=gevrLogoPixels()) {   /* the header's logo, as the launcher's */
        glGenTextures(1,&icon);glBindTexture(GL_TEXTURE_2D,icon);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,kGevrLogoW,kGevrLogoH,0,GL_RGBA,GL_UNSIGNED_BYTE,px);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    }
}
// The in-game panel's frame. Returns a GEVR_PANEL_ action.
int panelFrame() {
    GevrPanelView v;
    v.online=netIsActive();
#ifdef GEVR_FLAT
    v.touchLayout=flatTouchSeenAny()!=0;
#endif
    v.settings=gevrSettingsLive();   /* the settings table (gevr_settings.c) */
#ifdef GEVR_FLAT
    v.settings.drawKbm=drawPauseKbm;
    v.settings.drawGamepad=drawPauseGamepad;
#endif
    const int stage=bossGetStageNum();
    if(stage!=90) {   /* no health, armour or radar over the menus */
        gevrPanelGauges(v.gauges);   /* the online pause's health and armour, solo too */
        gevrPauseLocalRadar(&v.radar);
    }
    if(v.online&&inLobby()) {   /* its Settings and Friends: leaving is the page's own */
        v.menus=true;
        if(gevrSessionNoticePending())v.drawNotice=gevrTitleNoticeDraw;
        snprintf(v.session,sizeof(v.session),"%s",v.drawNotice?"In the lobby":"Settings");
    } else if(v.online) {
        if(gevrSessionNoticePending())v.drawNotice=gevrTitleNoticeDraw;
        snprintf(v.session,sizeof(v.session),"%s",netCoopActive()?gevrCoopStageLabel((uint8_t)stage):netStageName(netStageIndexOf((uint8_t)netGetLobbyStage())));
        snprintf(v.status,sizeof(v.status),"%s",netCoopActive()?netDifficultyName(netGetMatchConfig()->difficulty):"Match continues while this menu is open");
    } else if(stage==90) {   /* LEVELID_TITLE: Options, every setting (docs/in-game-launcher.md), or a question */
        v.menus=true;
        /* the header names it: the page below has no heading of its own (every row it has) */
        if(gevrTitleNoticePending())v.drawNotice=gevrTitleNoticeDraw;
        else v.drawOptions=gevrOptionsDraw;
        snprintf(v.session,sizeof(v.session),"%s",v.drawOptions?"Options":"In the menus");
    }
    else {
        const char*mission=gevrCoopStageLabel((uint8_t)stage);
        if(mission&&mission[0])snprintf(v.session,sizeof(v.session),"%s",mission);
        snprintf(v.status,sizeof(v.status),"%s",netDifficultyName(lvlGetSelectedDifficulty()));
    }
#ifdef GEVR_IOS
    /* iOS: the app closes, and opening it again comes back at the title */
    snprintf(v.note,sizeof(v.note),"%s",v.menus?"":v.online?"Leaving closes the game; open it again to play on.":"Closing does not save this mission.");
#else
    snprintf(v.note,sizeof(v.note),"%s",v.menus?"":v.online?"Leaving disconnects you from this match.":"Leaving does not save this mission.");
#endif
    v.drawAchievements=gevrAchievementsPage;   /* docs/achievements.md */
    gevrAchievementsLabel(v.achievementsLabel,sizeof(v.achievementsLabel));
    return gevrDrawPanelWindow(v,panelUi,(ImTextureID)(intptr_t)icon);
}
}
/* the lobby's page of a player (src/game/gevr_lobby.inc.h) */
extern "C" int gevrFriendState(int slot) {
    const int relation=friendRelation(slot);
    return relation==GEVR_RELATION_SELF || gevrFriends().status=="ready"?relation:(int)GEVR_RELATION_UNKNOWN;
}
/* Add friend, or their request accepted, as the launcher's roster sent it */
extern "C" void gevrFriendAsk(int slot) {
    std::string requestId;
    const int relation=friendRelation(slot,&requestId);
    const char*code=netGetSlotFriendCode(slot);
    if(relation==GEVR_RELATION_REQUEST){gevrFriendsSend("answer|"+requestId+"|1");return;}
    /* (the window's button already noted the code as asked, so it reads Sent here) */
    if(!code || !code[0] || relation==GEVR_RELATION_FRIENDS || relation==GEVR_RELATION_BLOCKED || relation==GEVR_RELATION_SELF)return;
    if(relation==GEVR_RELATION_NONE)gevrFriendsAsked().push_back(code);
    gevrFriendsSend(std::string("add|")+code);
}
extern "C" void gevrNativePauseRender(void) {
    const bool open=gevrNativePauseOpen()!=0;
    vr_screen_set_overlay(open);
    /* Drawn with the eyes only (vr_end_eye_render): a window shut and opened again while no eye
     * was drawn (a stage load: Retry, a host's next map) never saw itself close, so it opened
     * where it was last placed, not in front of the head (owner 2026-12-09, Your House: the
     * pause after he died came up where he had stood at the start). Unseen for half a second
     * counts as closed. */
    static Uint32 shownAt;
    const Uint32 nowMs=SDL_GetTicks();
    const bool unseen=wasOpen&&nowMs-shownAt>500;
    if(unseen&&open)vr_log("pause: open again after %u ms unseen; placed in front of the head",(unsigned)(nowMs-shownAt));
    if(open)shownAt=nowMs;
    if(!open||unseen){
        if(wasOpen){
#ifdef GEVR_FLAT
            gevrKeybindCancelCapture(gevrKeybindLive(), keybindUi);
            gevrOptionsKeybindFrameEnd();
#endif
            vr_screen_set_width_scale(1.0f);gevrTextInputEnd();
        }   /* the game's own screen is 4:3 */
        wasOpen=false;
        if(!open)return;
    }
    /* hold Menu: solo, and over a lobby's pages, the panel; in a match its own window
     * on its Settings tab (one screen) */
    const bool hold=gevrPanelIsOpen()!=0;
    /* Your House's safety warning takes the panel online too (asked in the Horde lobby), as a photo's file list does */
    const bool panel=(hold&&(!netIsActive()||inLobby()))||gevrSessionNoticePending();
    GLint drawFbo,readFbo,viewport[4],scissor[4],boundTexture;GLfloat clear[4];
    const bool scissorOn=glIsEnabled(GL_SCISSOR_TEST);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&drawFbo);glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&readFbo);
    glGetIntegerv(GL_VIEWPORT,viewport);glGetIntegerv(GL_SCISSOR_BOX,scissor);glGetFloatv(GL_COLOR_CLEAR_VALUE,clear);
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&boundTexture);
    ImGuiContext*previous=ImGui::GetCurrentContext();
    if(!context)initialize();else ImGui::SetCurrentContext(context);
    auto&io=ImGui::GetIO();const Uint64 now=SDL_GetPerformanceCounter();
    /* the surface and the Friends side panel, open or folded */
    const int canvasW=gevrSurfaceCanvasW();
    io.DisplaySize=ImVec2((float)canvasW,(float)kGevrSurfaceH);
    vr_screen_set_width_scale((float)canvasW/(float)kGevrSurfaceW);
    io.DeltaTime=last?fmaxf(.001f,fminf(.1f,(float)(now-last)/SDL_GetPerformanceFrequency())):1.f/72;last=now;
    vr_screen_set_visible(1);
    if(!wasOpen || panel!=wasPanel || hold!=wasHold){
        ui=GevrPauseUi();panelUi=GevrPanelUi();if(hold)ui.tab=GEVR_PAUSE_SETTINGS;
        else if(returnTab>=0)ui.tab=returnTab;
        returnTab=-1;
        if(!wasOpen){vr_screen_recenter();gevrTextInputBegin();}io.ClearInputKeys();popupLastFrame=false;
    }
    gevrTextInputFeed(io);
    gevrFeedPauseInput(!wasOpen || panel!=wasPanel || hold!=wasHold);wasOpen=true;wasPanel=panel;wasHold=hold;
    ImGui_ImplOpenGL3_NewFrame();ImGui::NewFrame();
    gevrFriendsNavCross();   /* a pad or the remote into the Friends panel and back */
    /* last frame's too: ImGui's own B closes a popup or combo inside NewFrame, so by now it
     * may be gone, and that B would close the whole panel with it */
    const bool popupWasOpen=popupLastFrame||ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel);
    int action=GEVR_PAUSE_NONE,panelAction=GEVR_PANEL_NONE;
    bool joinFriend=false;
#ifdef GEVR_FLAT
    /* Escape closes what F10, a pad's Back or a page's Settings row opened, as a pad's B does (a
     * keyboard could open it and only F10 closed it, 2026-12-28). A match's own pause window is
     * its START's (input.c), which Escape is there. */
    const bool escape=hold&&!popupWasOpen&&!io.WantTextInput&&!inputIsBindingCapture()&&ImGui::IsKeyPressed(ImGuiKey_Escape,false);
#endif
    if(panel) {
        panelAction=panelFrame();
        drawFriends();
        joinFriend=confirmJoin();
        /* Invite at the title: the private lobby it hosts comes up (gevrOnlineTick), not the panel */
        if(!netIsActive()&&gevrFriendsHostRequested()){vr_log("friends: inviting from the title: hosting a private lobby");panelAction=GEVR_PANEL_RESUME;}
#ifdef GEVR_FLAT
        if(escape||(!popupWasOpen&&!inputIsBindingCapture()&&ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight)))panelAction=GEVR_PANEL_RESUME;
#else
        if(!popupWasOpen&&ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight))panelAction=GEVR_PANEL_RESUME;
#endif
    } else {
    GevrPauseView view;view.horde=netHordeActive()!=0;view.hordeDefeated=gevrHordeDefeated()!=0;view.coop=netCoopActive()!=0;view.host=netIsHost();view.capacity=view.coop?4:netGetMaxPlayers();
    view.canStart=!view.coop&&gevrPauseActionAvailable("START MATCH");
    view.hordeAlone=view.horde&&(netHordeSoloActive()||netGetHumanPlayerCount()<=1);
    view.soloWarmup=!view.coop&&netGetContenderCount()==1;view.practice=netPracticeActive()!=0;
    view.startRequested=netHostStartRequested()!=0;view.rosterReady=netRoundRosterReady()!=0;
    view.voting=gevrNetConfigGet(CFG_NEXT_ROUND)==NET_NEXT_VOTE;view.warmup=netGetPhase()==NET_PHASE_WARMUP;
    view.canReturn=!view.coop&&gevrPauseActionAvailable("RETURN TO LOBBY");view.countdown=netCountdownSecondsLeft();view.localReady=netLocalReady()!=0;
    view.localWatcher=gevrLocalIsPermanentSpectator()!=0;   /* int: net_core.c's bool is not C++'s (test_net_bool_abi.py) */
    view.settings=gevrSettingsLive();
#ifdef GEVR_FLAT
    view.settings.drawKbm=drawPauseKbm;
    view.settings.drawGamepad=drawPauseGamepad;
    view.handicap=!view.coop&&!view.horde;
    view.teams=view.handicap&&netScenarioHasTeams(gevrNetConfigGet(CFG_SCENARIO));
#endif
    view.portraits=true;   /* the game's own screens: in the view, or in stereo on the head-locked HUD (mpmenu.c) */
    snprintf(view.code,sizeof(view.code),"%s",netGetLobbyCode());   /* every online game's, private ones above all */
    view.voice=!view.practice;view.muteOthers=netVoiceMuteOthers()!=0;   /* Practice's others are bots */
    view.friendsReady=gevrFriends().status=="ready";   /* Add friend / Accept on a player's name (as the ghosts page) */
    /* a split screen's setup is each player's folder; one player's is this window (mpmenu.c gevrMpOptionsAsMenu) */
    view.setup=gevrMpOptionsAvailable(netGetLocalSlot())!=0 && netLocalSlotCount()>1;
    snprintf(view.session,sizeof(view.session),"%s",view.coop?gevrCoopStageLabel((uint8_t)bossGetStageNum()):netStageName(netStageIndexOf((uint8_t)netGetLobbyStage())));
    snprintf(view.status,sizeof(view.status),"%s",view.coop?netDifficultyName(netGetMatchConfig()->difficulty):view.countdown>0?"Match is starting":netGetPhase()==NET_PHASE_IN_PROGRESS?"Match continues while this menu is open":"Warmup / next round");
    if(view.horde) {
        snprintf(view.session,sizeof(view.session),"Horde: %s%s",netHordeStageName((unsigned)bossGetStageNum()),
                 netRoundHouse()?" (Your House)":"");
        gevrHordeText(view.status,sizeof(view.status));
        const HordeState *s=gevrHordeState();
        int me=netGetLocalSlot();
        uint32_t pts=(me>=0 && me<4)?s->credits[me]:s->credits[0];
        snprintf(view.hordeStats,sizeof(view.hordeStats),"Points: %u   Waves: %u   Time: %u:%02u   Kills: %u   Revives: %u",
            pts,s->completed,s->elapsed/3600,(s->elapsed/60)%60,s->kills,s->revives);
        /* the setup break: the first wave waits for the host's START WAVE */
        view.hordeSetup=netHordeSetupBreak()!=0;view.hordeCanStart=gevrPauseActionAvailable("START WAVE")!=0;
        view.hordeRestart=netHordeRestartPending()!=0;view.hordeWave=(int)s->completed+1;
        if(view.hordeSetup) {
            if(view.host)snprintf(view.status,sizeof(view.status),"Setup: start wave %d when ready",view.hordeWave);
            else snprintf(view.status,sizeof(view.status),"Setup: waiting for the host");
        }
    }
    if(!view.coop && !view.horde && netGetPhase()==NET_PHASE_IN_PROGRESS) {
        const int left=gevrPauseMatchClock(view.clock,sizeof(view.clock));
        view.clockEnding=left>=0&&left<=60;
    }
    if(!view.coop && !view.countdown) {
        int seconds=netWarmupSecondsLeft();
        if(view.startRequested) {
            /* the gate the START waits on: a side short or over is no one's READY */
            const int wait=netHostStartWaitReason();
            snprintf(view.status,sizeof(view.status),"%s",wait==NET_START_WAIT_TEAMS?"Waiting for teams: a side is over or short":
                     wait==NET_START_WAIT_LOADING?"Waiting for players to load":
                     wait==NET_START_WAIT_CLOCKS?"Waiting for players' connections":"Waiting for ready / loading players");
        }
        else if(seconds>0)snprintf(view.status,sizeof(view.status),"Warmup %d:%02d - host can start early",seconds/60,seconds%60);
    }
    gevrPauseLocalGauges(view.gauges);
    gevrPauseLocalRadar(&view.radar);
    view.spectators=netGetSpectatorCount();
    const int leadSpec=netGetLeadSpectatorSlot();
    const NetMsgLobbyState*lobby=netGetLobbyState();
    for(int slot=0;slot<(view.coop?4:8);slot++)if(netLobbySlotConnected(slot)) {
        auto&p=view.players[view.count++];snprintf(p.name,sizeof(p.name),"%s",netGetSlotName(slot)?netGetSlotName(slot):"Player");
        p.slot=slot;p.loaded=lobby->slots[slot].loaded!=0;p.spectator=lobby->slots[slot].spectator!=0;
        p.permanentSpectator=netSlotIsPermanentSpectator(slot);p.director=(slot==leadSpec);
        p.watchNext=netSlotWantsToWatch(slot)!=0;   /* a player's WATCH NEXT ROUND (net_core.c netRetireWatchers) */
        p.canKick=netHostCanKickPlayer(slot)!=0;p.bot=lobby->slots[slot].is_bot!=0;
        snprintf(p.character,sizeof(p.character),"%s",netCharacterName(gevrNetSlotChr(slot)));p.host=slot==netGetHostSlot();
        snprintf(p.device,sizeof(p.device),"%s",netGetSlotDeviceName(slot));
        {   /* their friend code and what the friends list says of it: the name's menu (Add friend) */
            const char*code=netGetSlotFriendCode(slot);
            snprintf(p.friendCode,sizeof(p.friendCode),"%s",code?code:"");
            p.friendRelation=friendRelation(slot);
        }
        p.ready=lobby->slots[slot].ready!=0;p.down=view.coop&&gevrCoopDowned(slot);p.ping=netGetSlotPing(slot);
        if(!view.coop)gevrPausePlayerStats(slot,&p.points,&p.kills,&p.losses);
    }
    action=gevrDrawPauseWindow(view,ui,(ImTextureID)(intptr_t)icon);
    drawFriends();
    joinFriend=confirmJoin();
#ifdef GEVR_FLAT
    if(escape||(!popupWasOpen&&!inputIsBindingCapture()&&ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight)))action=GEVR_PAUSE_RESUME;
#else
    if(!popupWasOpen&&ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight))action=GEVR_PAUSE_RESUME;
#endif
    }
#ifndef GEVR_FLAT   /* the controllers' pointer spot; a window has its own cursor, a phone none */
    if(io.MousePos.x>=0&&io.MousePos.y>=0) {
        ImGui::GetForegroundDrawList()->AddCircleFilled(io.MousePos,8,IM_COL32(255,214,120,255));
        ImGui::GetForegroundDrawList()->AddCircle(io.MousePos,11,IM_COL32(255,255,255,255));
    }
#endif
#ifdef GEVR_FLAT
    /* a binds page not drawn this frame (another tab, another window) ends its capture */
    gevrKeybindFrameEnd(gevrKeybindLive(), keybindUi);
    gevrOptionsKeybindFrameEnd();
    flatLauncherDrawPointer();
#endif
    popupLastFrame=ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel);
    ImGui::Render();gevrTextInputShow(io);glBindFramebuffer(GL_FRAMEBUFFER,framebuffer);glViewport(0,0,canvasW,kGevrSurfaceH);glDisable(GL_SCISSOR_TEST);
    glClearColor(.06f,.06f,.06f,1);glClear(GL_COLOR_BUFFER_BIT);ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    vr_screen_present_tex2d(texture,canvasW,kGevrSurfaceH);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,(GLuint)drawFbo);glBindFramebuffer(GL_READ_FRAMEBUFFER,(GLuint)readFbo);
    glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);glScissor(scissor[0],scissor[1],scissor[2],scissor[3]);
    if(scissorOn)glEnable(GL_SCISSOR_TEST);else glDisable(GL_SCISSOR_TEST);
    glClearColor(clear[0],clear[1],clear[2],clear[3]);glBindTexture(GL_TEXTURE_2D,(GLuint)boundTexture);
    vr_pointer_draw();ImGui::SetCurrentContext(previous);
    if(joinFriend){leaveForFriend();return;}
    if(panelAction==GEVR_PANEL_RESUME)gevrNativePauseResume();
    if(panelAction==GEVR_PANEL_LEAVE){vr_log("panel: back to the title");leaveGame();return;}
#ifdef GEVR_FLAT
    if(panelAction==GEVR_PANEL_TOUCH_LAYOUT){vr_log("panel: touch layout editor");flatTouchEditBegin();}
#endif
    if(action==GEVR_PAUSE_HORDE_RETRY){gevrNativePauseResume();netHordeRetry();}
    if(action==GEVR_PAUSE_HORDE_START){gevrPauseAction("START WAVE");gevrNativePauseResume();}   /* while it is still the window's player's */
    if(action==GEVR_PAUSE_RESUME)gevrNativePauseResume();
    /* the window closes on the game's Select Character screen (in stereo on the
     * head-locked HUD); choosing or B comes back here (the headset's Menu closes both, input.c) */
    if(action==GEVR_PAUSE_CHARSEL||action==GEVR_PAUSE_STAGESEL||action==GEVR_PAUSE_STAGEVOTE||action==GEVR_PAUSE_HANDICAP||
       action==GEVR_PAUSE_TEAMSEL||action==GEVR_PAUSE_SETUP)returnTab=ui.tab;
    if(action==GEVR_PAUSE_CHARSEL){gevrNativePauseResume();gevrCharSelOpen(netGetLocalSlot(),0);}
    if(action==GEVR_PAUSE_STAGESEL||action==GEVR_PAUSE_STAGEVOTE){gevrNativePauseResume();gevrStageSelOpen(netGetLocalSlot(),action==GEVR_PAUSE_STAGEVOTE);}
    if(action==GEVR_PAUSE_HANDICAP){gevrNativePauseResume();gevrHandicapOpen(netGetLocalSlot());}
    if(action==GEVR_PAUSE_TEAMSEL){gevrNativePauseResume();gevrTeamSelOpen(netGetLocalSlot());}
    /* the folder; its PREVIOUS comes back to this window */
    if(action==GEVR_PAUSE_SETUP){gevrNativePauseResume();gevrMpOptionsFromPause(netGetLocalSlot());}
    if(action==GEVR_PAUSE_LEAVE)leaveGame();
    if(action==GEVR_PAUSE_COPY_CODE){   /* the invite link, as v0.5.34's Copy Invite Link */
        char link[96];gevrInviteLink(netGetLobbyCode(),link,sizeof(link));
        inputCopyText(link);vr_log("pause: invite link %s copied",link);
    }
    if(action==GEVR_PAUSE_MUTE_OTHERS)netVoiceSetMuteOthers(!netVoiceMuteOthers());
    if(action==GEVR_PAUSE_ABORT&&netIsHost()&&netCoopActive()){gevrNativePauseResume();netCoopMissionEnded(NET_COOP_RESULT_ABORTED);}
    if(action==GEVR_PAUSE_REQUEST_VOTES)netHostRequestVotes();
    if(action>=GEVR_PAUSE_KICK_BASE && action<GEVR_PAUSE_KICK_BASE+8)netHostKickPlayer(action-GEVR_PAUSE_KICK_BASE);
    if(action>=GEVR_PAUSE_FRIEND_BASE && action<GEVR_PAUSE_FRIEND_BASE+8)gevrFriendAsk(action-GEVR_PAUSE_FRIEND_BASE);
}
#endif
