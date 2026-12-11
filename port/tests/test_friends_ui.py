"""Headless layout checks for the Friends sidebar and the in-game panel (production headers, bundled ImGui)."""
from pathlib import Path
import shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(prefix='gevr-friends-ui-') as temp:
    exe=Path(temp)/'friends_ui_native.exe'
    args=[shutil.which('g++') or 'g++','-std=c++17','-O2','-Iport/vr','-Iport/include','port/tests/friends_ui_native.cpp']
    args+=['port/vr/imgui/'+s for s in ('imgui.cpp','imgui_draw.cpp','imgui_tables.cpp','imgui_widgets.cpp')]
    subprocess.run(args+['-o',str(exe)],cwd=root,check=True)
    subprocess.run([str(exe)],cwd=root,check=True)

# Invite at the title hosts a private lobby for it (v0.5.34's launcher did): the panel's Friends use
# gevrFriendsPanelInvite with the title and the campaign's online play, and close for the lobby; the
# queue and the host request are vr_friends.cpp's, the hosting the online engine's (gevrOnlineTick)
pause=(root/'port/vr/vr_pause_menu.cpp').read_text(encoding='utf-8')
draw=pause[pause.index('void drawFriends()'):pause.index('bool confirmJoin()')]
assert 'gevrFriendsPanelInvite(ctx,netIsActive(),lobby,' in draw and 'bossGetStageNum()==90' in draw \
    and 'gevrOnlineAvailable()' in draw, "the title's Invite does not host: " + draw
assert 'if(!netIsActive()&&gevrFriendsHostRequested())' in pause, 'the panel stays over the lobby the invite hosts'
friends=(root/'port/vr/vr_friends.cpp').read_text(encoding='utf-8')
invite=friends[friends.index('void gevrFriendsInvite('):friends.index('bool gevrFriendsHostRequested(')]
assert 's_inviteQueue.push_back(friendId)' in invite and 's_hostRequest = true' in invite, invite
menus=(root/'port/vr/vr_menus.cpp').read_text(encoding='utf-8')
assert 'if (gevrFriendsTakeHostRequest() && !netIsActive() && clientJoinId.empty())' in menus, 'nothing hosts for an invite'
