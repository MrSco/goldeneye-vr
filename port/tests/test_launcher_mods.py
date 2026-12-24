"""Measure the actual Mods page at the Quest launcher size and font scale."""
from pathlib import Path
import shutil, subprocess, tempfile
root = Path(__file__).resolve().parents[2]
source = (root / 'port/vr/vr_menus.cpp').read_text()
start = source.index('struct ModPack {')
end = source.index('// Names: printable ASCII', start)
page = source[start:end]
split_start = source.index('static std::vector<std::string> gevrSplit(')
split_end = source.index('// Issue #25: the Mods page.', split_start)
fixture = r'''
#include "gevr_launcher_ui.h"
#include "gevr_modpack.h"
#include "gevr_romhack.h"
static int gevrCampaignChosen() { return 0; }
static const char *gevrCampaignModChosen() { return ""; }
static void gevrCampaignChoose(int, const char *) {}
static bool netIsActive() { return false; }
#include "gevr_romlayout.h"
#include "imgui/imgui_internal.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>
#include <sys/stat.h>
using Uint32 = unsigned;
static char g_ActiveExtTexPack[256];
static int VrGexGuns=1, bean; static int VrCampaign=0; /* GoldenEye; hack campaigns grey out Bean and GE-X */
static int VrBeanFillTextures=1, VrBloodPatch=0;   /* Mods: Bean HD fill, Wreck's blood patch */
static int VrBeanCommunityEdition=1, ceApplied;    /* Bean: the Community Edition (gevr_bean_ce.c) */
static int gevrBeanCeApplied() {return ceApplied;}
static int VrOddjobHat=0;          /* Mods: Oddjob's hat (PR #196), drawn when its pack is listed */
static int gevrHatAvailable() {return 1;}
static bool available;
static std::string raw;
static unsigned clockMs;
static void gevrJavaCommand(const char*,const char*) {}
static std::string gevrJavaString(const char*) {return raw;}
static void gevrBeanInit() {}
static int gevrBeanIsEnabled() {return bean;}
static int gevrBeanIsAvailable() {return available;}
static void gevrBeanSetEnabled(int v) {bean=v;}
static void vrSettingsSave() {}
static std::string gevrTakePickResult() {return {};}
static int fsFileSize(const char*) {return 0;}
static const char *gevrGexRomFile() {return "";}
static std::string dataDir() {return "this-fixture-has-no-ROM";}
static bool gevrOpenPicker(const char*) {return false;}
static int gevrRomImportReplace(const char *from, const char *to) {return rename(from, to) == 0;}   /* gevr_romimport.c */
static void vr_log(const char*,...) {}
#define ANDROID 1
static int gevrAndroidJava = 1;
/* PRODUCTION */
int main(){
    ImGui::CreateContext();auto &io=ImGui::GetIO();io.DisplaySize=ImVec2(1280,960);
    io.DeltaTime=1.f/72;io.IniFilename=nullptr;io.LogFilename=nullptr;
    io.FontGlobalScale=2.2f;ImGui::GetStyle().ScaleAllSizes(2.2f);
    unsigned char *pixels;int w,h;io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);
    for(const char* state : {"none","installed","downloading","installing","importing","patching","error"})
for(ceApplied=0;ceApplied<2;ceApplied++)
    for(int update=0;update<2;update++)for(bean=0;bean<2;bean++){
        available=bean;raw.clear();
        for(const char *id : {"ge007-hd","ge007-hd-ai","ge007-bean"})
            raw+=std::string(id)+"\tPack\tCredit\tgithub.com/credit\t2026.10.11.1\t374\t"+state+"\t100\t"+
                (!strcmp(state,"error")?"A long download failure message that exceeds the column width and must stay on one line.":"")+"\t"+(update?"2026.10.11.2":"")+"\n";
        for(int pass=0;pass<3;pass++){
            ImGui::NewFrame();ImGui::SetNextWindowPos(ImVec2(0,0));ImGui::SetNextWindowSize(io.DisplaySize);
            ImGui::Begin("Launcher",nullptr,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoSavedSettings);
            ImGui::Dummy(ImVec2(0,ImGui::GetTextLineHeight()*2.2f+ImGui::GetStyle().ItemSpacing.y));
            ImGui::Separator();ImGui::Button("ROM: ok",ImVec2(-1,0));ImGui::Separator();
            clockMs+=300;
            // the Mods tab (gevrLauncherTabRows): the top tab row, then the page above START's footer
            ImGui::Dummy(ImVec2(0,ImGui::GetFrameHeight()));
            gevrLauncherBeginPage("launcher-page",gevrLauncherFooterHeight());
            gevrModsPage(clockMs,ImVec4(1,.8f,.3f,1),ImVec4(.5f,1,.5f,1),ImVec4(1,.5f,.4f,1));
            auto *win=ImGui::GetCurrentWindow();
            const bool over=win->DC.CursorMaxPos.y>win->ClipRect.Max.y || win->DC.CursorMaxPos.x>win->ClipRect.Max.x;
            const ImVec2 extent=win->DC.CursorMaxPos, limit=win->ClipRect.Max;
            ImGui::EndChild();
            if(pass==2 && over){
                std::fprintf(stderr,"Mods overflow: %s update%d bean%d ce%d extent %.1f %.1f limit %.1f %.1f\n",state,update,bean,ceApplied,extent.x,extent.y,limit.x,limit.y);return 1;
            }
            ImGui::End();ImGui::Render();
        }
    }
    // The Campaigns tab with a restart pending and long install feedback.
    s_modsView.mods.resize(150);
    s_modsView.choosing = true;
    s_modsView.archive.count = 12;
    for (int i=0; i<12; ++i)
        snprintf(s_modsView.archive.names[i], 256, "Version %d/Long campaign filename with difficulty variants.xdelta", i);
    s_modsView.message = "Installed a community campaign with a deliberately long filename. Select it under Campaign. Custom game code may differ.";
    for (int i=0; i<4; ++i) {
        s_modsView.choosing = i == 0 || i == 2;
        s_modsView.packPicker = s_modsView.busy = i == 3;
        s_modsView.progress = 42;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0,0));
        ImGui::SetNextWindowSize(ImVec2(1244,700));
        ImGui::Begin("Campaigns",nullptr,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoSavedSettings);
        ImGui::Dummy(ImVec2(0,2*ImGui::GetFrameHeightWithSpacing()));
        gevrLauncherBeginPage("campaigns-page",3*ImGui::GetFrameHeightWithSpacing());
        ImGui::Button("GoldenEye 007 (USA)   Change...");
        ImGui::TextUnformatted("CAMPAIGN"); ImGui::SameLine();
        int campaign=0; const bool installed[5]={true,true,true,true,true};
        char id[GEVR_MOD_ID_MAX+1]={};
        gevrCampaignCombo(&campaign,installed,false,ImGui::GetFontSize()*28,id);
        ImGui::TextWrapped("This community campaign uses its own save and requires all players to have the same pack.");
        gevrHackLibrary(ImVec4(1,.8f,.3f,1),ImVec4(.5f,1,.5f,1),ImVec4(1,.5f,.4f,1));
        auto *win=ImGui::GetCurrentWindow();
        if (i>=1 && (win->DC.CursorMaxPos.y>win->ClipRect.Max.y || win->DC.CursorMaxPos.x>win->ClipRect.Max.x)) {
            fprintf(stderr,"Campaigns overflow: %.1f %.1f limit %.1f %.1f\n",win->DC.CursorMaxPos.x,win->DC.CursorMaxPos.y,win->ClipRect.Max.x,win->ClipRect.Max.y);
            return 1;
        }
        ImGui::EndChild(); ImGui::End(); ImGui::Render();
    }
    ImGui::DestroyContext();puts("PASS: production Mods tab, including Bean and its Community Edition, progress, errors and updates, fits above START at Quest font size without scrolling");
}
'''
with tempfile.TemporaryDirectory(prefix='gevr-mods-ui-') as d:
    generated=Path(d)/'mods.cpp';out=Path(d)/'mods.exe'
    generated.write_text(fixture.replace('/* PRODUCTION */',source[split_start:split_end]+page))
    subprocess.run([shutil.which('g++') or 'g++','-std=c++17','-O2','-Iport/vr','-Iport/include',str(generated),
        *['port/vr/imgui/'+f for f in ('imgui.cpp','imgui_draw.cpp','imgui_tables.cpp','imgui_widgets.cpp')],'-o',str(out)],cwd=root,check=True)
    subprocess.run([str(out)],cwd=root,check=True)
