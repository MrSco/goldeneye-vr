"""The pre-match lobby's folder pages, played (owner, 2026-12-28: "we should normalize all the lobbies... we want
consistancy like all these was built into the native game and screens"; src/game/gevr_lobby.inc.h): hidden PC copies,
real pads, keys, the mouse and a finger, and what each page says read from the log ("lobby: slot N sees ...").

  a. two copies, host and guest: both on the first page, the match and both players in its table; the guest's START
     tab is their READY and its undoing; the host's change shows on the guest's Multiplayer Options, which has it
     dimmed; a player's page and Kick, asked first on Keep Playing; Ask for Votes Now takes the guest to their map
     vote; the host's START counts down on both screens, closing the photos a guest votes on, and B stops it; Kick
     asked about a guest who then leaves is about nobody, though a bot has their place; the guest kicked is out;
     one who comes to watch works the pages too, and votes; the host alone again has no ballot;
  b. one copy, the keys and the mouse: the pointer lights the row it is on and a click opens that one, Q (A) is the lit
     row's though the mouse rests on another, E and Escape go back; the wheel and the arrows turn Rules' pages; a click on PREVIOUS goes back, on
     Settings and Friends opens the panel, which closes back onto the page and chooses nothing on it; a finger does the
     same; Enter is the START tab, as on Practice and Hosting, and begins;
     The Sound page's volumes go down as well as up by a click, its switches both ways; PREVIOUS on Select
     Character leaves the character;
  c. one copy, two pads: the second player's own page beside the first's, each pad its own page
     only, the mouse, a finger and the wheel in the second's page nobody's, though the first is on Leave the Match?
     with Leave lit; START there is READY; Leave the Match?, Leave: the first player has the whole screen again;
  d. one copy and two bots: the host watches a match and, back in the lobby, asks to play the next.

Needs a PC build and the ROM. Nothing goes online (127.0.0.1).
# gevr_run_tests: hosts on the game's port
"""
import os
import re
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

os.environ.setdefault('GEVR_TEST_NO_PRESS_START', '1')

import test_catch_oddjob_sync as rig
from test_online_folder import LROWS, PREVIOUS, ROWS, TROWS, kill_copies
from test_split_playtest import find_build, find_rom

DOWN_X, UP_X = 457, 534   # the arrows of the Sound page's first value ("< 80% >")
INI = ('[VR]\nFrameRate=60\nScreenShape=0\nMpMode=0\nMpScenario=0\nMpBotMode=0\nMpStage=27\nMpLobby=1\nMpWarmup=0\n'
       'PlayerName=%s\n')


class Copy(rig.Copy):
    """a copy driven as it runs: each press waits for what it should bring"""

    def __init__(self, build, rom, folder, name, extra=''):
        rig.INI = INI % name + extra
        super().__init__(build, rom, folder)
        self.mark = 0
        self.done = 0.0   # when the last script's lines have been pressed and answered
        self.again = False   # its game started itself again (at Online, out of a match): another process

    def alive(self):
        return self.again or super().alive()

    def do(self, *lines, gap=350):
        """script lines ("pad a", "key Return", "mouse 300 400", "click"), gap ms apart (0: all at once), from now on"""
        end = time.time() + 10
        path = self.folder / 'gevr_script.txt'
        while path.exists() and time.time() < end:
            time.sleep(0.05)
        self.mark = len(self.log())
        out = []
        for k, line in enumerate(lines):
            words = line.split()
            if words[0] in ('key', 'click') or words[0].startswith('pad'):
                line += ' 100'
            out.append(f'{100 + gap * k} {line}')
        tmp = path.with_suffix('.tmp')
        tmp.write_text('\n'.join(out) + '\n')
        os.replace(tmp, path)
        self.done = time.time() + 0.9 + gap * (len(lines) - 1) / 1000

    def sees(self, pattern, slot=0, secs=12, fresh=True):
        """slot's page as last said matches pattern (fresh: said since the last do)"""
        end = time.time() + secs
        while True:
            said = re.findall(rf'lobby: slot {slot} sees (.*)', self.log()[self.mark if fresh else 0:])
            if said and re.search(pattern, said[-1]):
                return True
            if time.time() > end or not self.alive():
                self.last = said[-1] if said else '(nothing said)'
                return False
            time.sleep(0.1)

    def to(self, label, slot=0, press='pad dpdown'):
        """down to the line of that name (a page comes back to the line it was left on)"""
        def lit():
            said = re.findall(rf'lobby: slot {slot} sees (.*)', self.log())
            self.last = said[-1] if said else ''
            return re.findall(r'> ([^:;,|]*)', self.last)[-1:]

        time.sleep(max(0.0, self.done - time.time()))   # the page this starts from: not the one a press is leaving
        for _ in range(20):
            was = lit()
            if re.search(rf'> {label}', self.last):
                return True
            self.do(press)
            # the press has got it to another line: a page that said itself again for a ping (every
            # second) was taken for that, and the press too many went past the line (2026-12-28)
            rig.wait(lambda: lit() != was, 3, [self])  # noqa: B023
        return False

    def logs(self, text, secs=12):
        end = time.time() + secs
        while text not in self.log()[self.mark:]:
            if time.time() > end or not self.alive():
                return False
            time.sleep(0.1)
        return True


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-lobby-pages-'))
    failed = []

    def check(name, ok, copy=None):
        print(('PASS ' if ok else 'FAIL ') + name, flush=True)
        if not ok:
            failed.append(name)
            if copy is not None:
                print(f'     it said: {getattr(copy, "last", "")}', flush=True)
        return ok

    def hosted(name, extra=''):
        copy = Copy(build, rom, root / name.lower(), name, extra)
        copies.append(copy)
        copy.start()
        assert rig.wait(lambda: copy.has('vr: session driven'), 90, [copy]), f'{name} never came up'
        time.sleep(2)
        copy.net('host deathmatch')
        assert copy.sees(r'"Lobby[^"]*" tab START: > Match: ', secs=90, fresh=False), f'{name} has no lobby: {copy.last}'
        return copy

    def pair(host):
        def kick():
            """from the first page to the guest's Kick, asked"""
            host.to('Guest, ')
            host.do('pad a')
            host.sees(r'"Guest" tab', 0)
            host.to('Kick', press='pad dpup')
            host.do('pad a')
            check('a. Kick asks', host.sees(r'"Kick Guest\?": Kick; > Keep Playing', 0), host)

        guest = Copy(build, rom, root / 'guest', 'Guest')
        copies.append(guest)
        try:
            guest.start()
            rig.wait(lambda: guest.has('vr: session driven'), 90, [guest, host])
            time.sleep(2)
            guest.net('join 127.0.0.1')
            slot = 1
            check('a. the guest has the lobby\'s first page, both in its table',
                  guest.sees(r'"Lobby[^"]*" tab READY: > Match: .*; Host, [^;]*, PC, Host.*; Guest, [^;]*, PC, Waiting', slot, 60, False), guest)
            check('a. the host sees them join, no ready asked of its own', host.sees(r'Guest, [^;]*, PC, Waiting.*\d of 2 ready', 0, 30, False), host)
            guest.do('pad start')
            check('a. START is the guest\'s READY', guest.sees(r'tab NOT READY.*Guest, [^;]*, PC, Ready', slot), guest)
            check('a. and the host\'s table says so', host.sees(r'Guest, [^;]*, PC, Ready.*2 of 2 ready', 0, 12, False), host)
            guest.do('pad start')
            check('a. START again takes it back', guest.sees(r'tab READY.*Guest, [^;]*, PC, Waiting', slot), guest)

            guest.do('pad a')
            check('a. the guest\'s Multiplayer Options are the host\'s to set',
                  guest.sees(r'"Multiplayer Options" tab READY: > Players: \S+ \(dim\).*The host sets this', slot), guest)
            host.do('pad a')
            check('a. the host\'s Level, played when nobody votes, stands beside their vote',
                  host.sees(r'"Multiplayer Options" tab START: .*; Level: [^;]+; .*Map Vote: No vote;', 0), host)
            was = check('a. the host on Game Length', host.to('Game Length: '), host) and \
                re.search(r'> Game Length: ([^;]*);', host.last).group(1)
            host.do('pad dpright')
            check('a. the d-pad\'s right changes it', host.sees(rf'> Game Length: (?!{re.escape(str(was))};)', 0), host)
            now = re.search(r'> Game Length: ([^;]*);', host.log()[host.mark:].split('sees')[-1])
            check('a. and the guest\'s page follows', bool(now) and guest.sees(rf'Game Length: {re.escape(now.group(1))} \(dim\)', slot, 12, False), guest)

            guest.do('pad b')
            guest.sees(r'"Lobby[^"]*"', slot)
            host.do('pad b', 'pad dpdown', 'pad dpdown', 'pad dpdown', 'pad dpdown', 'pad dpdown')
            check('a. down to the guest in the table, their hint', host.sees(r'> Guest, .*Add a friend, or kick', 0), host)
            host.do('pad a')
            check('a. their page: who they are, then what to do, on the first that does something',
                  host.sees(r'"Guest" tab START: Character: [^;]+; Plays on: PC; (?:Ping: \d+ ms; )?State: Waiting; > [^;]+; Kick', 0), host)
            host.do('pad dpup')
            check('a. up from it is the tab: the lines that are read are not stopped at', host.sees(r'> the tab', 0), host)
            host.do('pad dpup', 'pad a')
            check('a. Kick is asked first, on Keep Playing', host.sees(r'"Kick Guest\?": Kick; > Keep Playing', 0), host)
            host.do('pad a')
            check('a. Keep Playing: their page again, still in', host.sees(r'"Guest" tab', 0) and guest.alive()
                  and 'kicked' not in guest.log(), host)

            host.do('pad b')
            host.to('Match: ')
            host.do('pad a')
            host.sees('"Multiplayer Options"', 0)
            check('a. down to Rules, last on the match\'s page', host.to('Rules', press='pad dpdown'), host)
            host.do('pad a')
            check('a. its first line', host.sees(r'"Rules" tab START: > Handicaps: ', 0, 20), host)
            check('a. down to Ask for Votes Now', host.to('Ask for Votes Now'), host)
            host.do('pad a')
            check('a. the vote takes the guest from the first page to their map vote',
                  guest.sees(r'"Multiplayer Options".*> Map Vote: ', slot, 12, False), guest)
            guest.do('pad b')
            check('a. the first page says a vote is owed', guest.sees(r'"Lobby[^"]*".*> Vote for the next map', slot), guest)

            guest.do('pad start')
            guest.sees(r'PC, Ready', slot)
            guest.do('pad a')
            guest.sees(r'> Map Vote: ', slot)
            guest.do('pad a')
            time.sleep(1.5)   # the photos are up: the page under them says nothing
            check('a. the guest has the photos', 'lobby: slot' not in guest.log()[guest.mark:], guest)
            host.do('pad b', 'pad b', 'pad start')
            check('a. the host\'s START counts down, its tab stops it', host.sees(r'"Lobby[^"]*" tab CANCEL.*The match starts in \d.*(?:Cancel)', 0, 20), host)
            check('a. on the guest\'s screen too, the photos put away and the vote closed',
                  guest.sees(r'"Multiplayer Options".*> Map Vote: No vote \(dim\).*The match starts in \d', slot, 4), guest)
            host.do('pad b')
            check('a. B stops the countdown, and is not leaving', host.sees(r'"Lobby[^"]*" tab START.*\{?', 0) and 'on Leave' not in host.log()[host.mark:], host)
            check('a. for the guest as well, who may vote again',
                  guest.sees(r'> Map Vote: No vote;(?!.*starts in)', slot, 6, False), guest)
            guest.do('pad b')
            guest.sees(r'"Lobby[^"]*"', slot)

            # Kick, asked about a guest who leaves meanwhile: the bot in their place is not who was meant
            host.do('pad a')
            host.sees('"Multiplayer Options"', 0)
            host.to('Bots')
            host.do('pad a')
            host.sees(r'"Bots" tab', 0)
            host.do('pad a')
            check('a. bots fill the match', host.sees(r'"Bots" tab START: > Bots: Fill', 0), host)
            host.do('pad b')
            host.sees('"Multiplayer Options"', 0)
            host.do('pad b')
            check('a. the empty places are bots\' in the table', host.sees(r'"Lobby \((\d) of \1\)".*Guest, [^;]*, PC, Waiting; .*, Bot, Bot', 0), host)
            kick()
            guest.do('pad b')
            guest.sees(r'"Leave the Match\?": Leave; > Stay', slot)
            host.mark = len(host.log())
            guest.do('pad dpup')
            guest.sees(r'"Leave the Match\?": > Leave; Stay', slot)
            guest.do('pad a')
            check('a. they leave: the question goes, and with it the page', host.sees(r'"Lobby \((\d) of \1\)" tab START: (?!.*Guest,)', 0, 20), host)
            host.do('pad a')   # the A that was on its way
            host.sees('"', 0, 3)
            check('a. nobody was kicked', 'removed by the host' not in host.log(), host)
            host.do('pad b')
            check('a. and the bots are all there', host.sees(r'"Lobby \((\d) of \1\)" tab', 0, 6, False), host)

            rig.wait(lambda: 'net: ' not in guest.log() or guest.has('disconnected'), 5, [host])
            time.sleep(4)   # its game starts again at Online
            guest.mark, guest.again = 0, True
            guest.net('join 127.0.0.1')
            check('a. they come back, in a bot\'s place', host.sees(r'"Lobby \((\d) of \1\)".*Guest, [^;]*, PC, Waiting', 0, 60, False), host)
            kick()
            host.do('pad dpup')
            host.sees(r'"Kick Guest\?": > Kick; Keep Playing', 0)
            host.do('pad a')
            check('a. Kick, chosen: off the table, on the first page', host.sees(r'"Lobby[^"]*" tab START: (?!.*Guest,)', 0), host)
            before = guest.folder / 'gevr.prev.log'   # the guest's game starts again at Online, so its log is the one before
            check('a. and out of the game', rig.wait(lambda: 'Host removed this player' in guest.log() or
                                                     before.exists() and 'Host removed this player' in before.read_text(errors='replace'), 20, [host]))

            # who comes to watch has the pages too, and can leave by them
            time.sleep(4)
            guest.mark = 0
            guest.net('spectate 127.0.0.1')
            if check('a. a guest who only watches is in the lobby', host.sees(r'"Lobby \(\d of \d, 1 watching\)".*Guest, [^;]*, PC, (?:Watching|Director)', 0, 60, False), host):
                rig.wait(lambda: 'lobby: slot ' in guest.log(), 20, [guest])
                slot = int(re.findall(r'lobby: slot (\d) sees', guest.log())[-1])
                check('a. their pad steps its lines', guest.to('You: ', slot), guest)
                guest.do('pad dpup', 'pad a')
                check('a. they vote too, though the host alone plays', guest.sees(r'"Multiplayer Options".*; Map Vote: No vote;', slot), guest)
                guest.do('pad b')
                guest.sees(r'"Lobby', slot)
                guest.do('pad b')
                guest.sees(r'"Leave the Match\?": Leave; > Stay', slot)
                guest.do('pad dpup')
                guest.sees(r'"Leave the Match\?": > Leave; Stay', slot)
                guest.do('pad a')
                check('a. and B leaves', host.sees(r'"Lobby \(\d of \d\)" tab START: (?!.*Guest,)', 0, 20, False), host)
                host.to('Match: ')
                host.do('pad a')
                check('a. alone, the host has no ballot', host.sees(r'"Multiplayer Options" tab START: (?!.*Map Vote).*; Rules', 0), host)
                host.to('Rules')
                host.do('pad a')
                check('a. nor anyone to ask for votes', host.sees(r'"Rules" tab START: (?!.*Ask for Votes)', 0), host)
        finally:
            guest.stop()
            kill_copies(guest.folder)

    def sound(copy):
        """Player Options' Sound: a volume by its arrows, down as well as up, and the switches"""
        copy.to('Sound', press='key Down')
        copy.do('key Q')
        check('b. Sound', copy.sees(r'"Sound" tab START: > Music: < \d+% >; Effects: < \d+% >; Voices: < \d+% >; Microphone: '), copy)

        def percent():
            said = re.findall(r'lobby: slot 0 sees .*?Music: < (\d+)% >', copy.log())
            return int(said[-1]) if said else -1

        was = percent()
        for name, x, less in (('left', DOWN_X, True), ('right', UP_X, False)):
            copy.do(f'mouse {x} {ROWS[0]}', f'mouse {x + 2} {ROWS[0]}', 'click')
            rig.wait(lambda: percent() != was, 4, [copy])  # noqa: B023
            now = percent()
            check(f'b. a click on the {name} arrow: {was}% to {now}%', now < was if less else now > was, copy)
            was = now
        for name, line in (('Microphone', 'On|Off|Muted|Live'), ('Talk', 'Open mic|Push to talk|Toggle')):
            copy.to(name + ': ', press='key Down')
            value = lambda: re.findall(rf'> {name}: ([^;]*);', copy.log())[-1]  # noqa: B023,E731
            seen = [value()]
            for _ in range(2 if name == 'Microphone' else 3):
                copy.do('key Q')
                rig.wait(lambda: value() != seen[-1], 4, [copy])  # noqa: B023
                seen.append(value())
            check(f'b. {name} by Q, all the way round: {seen}', seen[0] == seen[-1] and len(set(seen)) == len(seen) - 1, copy)
        copy.do('key E')
        copy.sees('"Player Options"')

    def mouse(copy):
        x = 300
        copy.do(f'mouse {x} {TROWS[1] + 14}', f'mouse {x + 2} {TROWS[1] + 14}')
        check('b. the mouse lights the row it is on', copy.sees(r'; > You: '), copy)
        copy.do('click')
        check('b. a click opens it', copy.sees(r'"Player Options" tab START: > Character: '), copy)
        copy.do('key Down', 'key Down', 'key Down')
        check('b. the keys step the rows though the mouse rests on one', copy.sees(r'> Favorite Map: (?:Yes|No) \('), copy)
        copy.do('key Q')
        check('b. Q is the lit row\'s: the map kept', copy.sees(r'> Favorite Map: Yes \('), copy)
        copy.do('key Q')
        check('b. and again: not', copy.sees(r'> Favorite Map: No \('), copy)
        copy.to('Character: ', press='key Up')
        copy.do('key Q')
        check('b. Select Character', copy.logs('select character: slot 0 opens'), copy)
        copy.do(f'mouse {PREVIOUS[0]} {PREVIOUS[1]}', f'mouse {PREVIOUS[0] + 1} {PREVIOUS[1]}', 'click')
        check('b. a click on its PREVIOUS leaves the character', copy.logs('select character: slot 0 leaves it as it was'), copy)
        sound(copy)
        copy.do(f'mouse {PREVIOUS[0]} {PREVIOUS[1]}', f'mouse {PREVIOUS[0] + 1} {PREVIOUS[1]}', 'click')
        check('b. a click on PREVIOUS goes back', copy.sees(r'"Lobby[^"]*" tab START'), copy)
        copy.do(f'mouse {x} {TROWS[0] + 14}', f'mouse {x + 2} {TROWS[0] + 14}', 'click')
        copy.sees(r'"Multiplayer Options"')
        copy.do('key Up', 'key Up', 'key Q')
        check('b. Rules by the keys', copy.sees(r'"Rules" tab START: > Handicaps'), copy)
        copy.do(f'mouse {x} {LROWS[2]}', f'mouse {x + 2} {LROWS[2]}', 'wheel -1')
        check('b. the wheel turns the page', copy.logs('folder: rows 11 to '), copy)
        copy.do('wheel 1')
        check('b. and back', copy.logs('folder: rows 1 to 10 of '), copy)
        copy.do('key E')
        check('b. E goes back', copy.sees(r'"Multiplayer Options"'), copy)
        copy.do('key Escape')
        check('b. and Escape', copy.sees(r'"Lobby[^"]*"'), copy)
        copy.do(f'mouse {x} {TROWS[3] + 14}', f'mouse {x + 2} {TROWS[3] + 14}', 'click')
        check('b. a click on Settings and Friends opens the panel', copy.logs('panel: open'), copy)
        copy.do('shot panel', 'key Down', 'key Up')
        time.sleep(2)
        check('b. under it the page takes no key', 'lobby: slot 0 ' not in copy.log()[copy.mark:], copy)
        copy.do('key Escape')
        time.sleep(2)
        check('b. Escape closes it and chooses nothing on the page', 'lobby: slot 0 on ' not in copy.log()[copy.mark:], copy)
        copy.do('key Down')
        check('b. the page has the keys again', copy.sees(r'"Lobby[^"]*" tab START.*; > [^;]*, PC, Host'), copy)
        # a finger: down on a row and up again is its choice
        copy.do(f'touch down {x} {TROWS[1] + 14}', 'touch up')
        check('b. a finger\'s tap opens a row', copy.sees(r'"Player Options"'), copy)
        copy.do(f'touch down {PREVIOUS[0]} {PREVIOUS[1]}', 'touch up')
        check('b. and PREVIOUS', copy.sees(r'"Lobby[^"]*"'), copy)
        time.sleep(1)   # the finger is let go: a page takes nothing while what chose the one before is held
        copy.do('key Return')
        check('b. Enter is START: the practice begins', copy.logs('net: config applied: stage 27', 40), copy)

    def split(copy):
        copy.do('pad2 start')
        check('c. the second pad\'s START: in, with a page of their own', copy.sees(r'"Lobby[^"]*" tab NOT READY.*> Match: .*; You: ', 1), copy)
        copy.do('pad2 dpdown')
        check('c. their pad on it', copy.sees(r'"Lobby[^"]*".*> You: ', 1), copy)
        check('c. the first player\'s stays as it was', not re.search(r'lobby: slot 0 on ', copy.log()[copy.mark:]), copy)
        copy.do('pad dpdown', 'pad a')
        check('c. the first pad on the first\'s page', copy.sees(r'"Player Options"', 0), copy)
        check('c. and not the second\'s', not re.search(r'lobby: slot 1 on ', copy.log()[copy.mark:]), copy)
        copy.do('mouse 750 450', 'mouse 752 452', 'click')
        time.sleep(1.5)
        check('c. a click in the second\'s page is nobody\'s', not re.search('lobby: slot |select character', copy.log()[copy.mark:]), copy)
        # what leaves the match, one press away on the first's page: the mouse come from there with its click at
        # once, a finger and the wheel on the second's page choose nothing on it
        copy.do('mouse 250 450', 'pad b')
        copy.sees(r'"Lobby[^"]*"', 0)   # (each page before the next press: two in one frame of a busy machine are one)
        copy.do('pad b')
        copy.sees(r'"Leave the Match\?": Leave; > Stay', 0)
        copy.do('pad dpup')
        check('c. the first asked to leave, Leave lit', copy.sees(r'"Leave the Match\?": > Leave; Stay', 0), copy)
        for name, lines in (('a click there as it arrives', ('mouse 750 450', 'click')), ('a finger there', ('touch down 750 450', 'touch up')),
                            ('the wheel there', ('mouse 751 451', 'wheel -1'))):
            copy.do(*lines, gap=0 if name.startswith('a click') else 200)
            time.sleep(1.5)
            check(f'c. {name} is not the first\'s A', copy.alive() and 'lobby: slot 0 on ' not in copy.log()[copy.mark:] and
                  copy.sees(r'"Leave the Match\?": > Leave; Stay', 0, 1, False), copy)
        copy.do('pad dpdown')
        copy.sees(r'"Leave the Match\?": Leave; > Stay', 0)
        copy.do('pad a')
        copy.sees(r'"Lobby[^"]*"', 0)
        copy.do('pad a')
        copy.sees(r'"Player Options"', 0)
        copy.do('pad2 start')
        check('c. START is the second\'s READY, taken back', copy.sees(r'"Lobby[^"]*" tab READY', 1) and
              copy.sees(r'1 of 2 ready', 0), copy)
        copy.do('pad2 b')
        check('c. B on the second\'s first page asks', copy.sees(r'"Leave the Match\?": Leave; > Stay', 1), copy)
        copy.do('pad2 dpup')
        copy.sees(r'"Leave the Match\?": > Leave; Stay', 1)
        copy.do('pad2 a')
        check('c. Leave: the first player alone again', copy.logs('online seats cleared (one local player)'), copy)
        copy.do('pad b')
        check('c. whose page goes on, with nobody else in its table', copy.sees(r'"Lobby[^"]*" tab START(?!.*Two \(2\))', 0), copy)

    def watcher(copy):
        copy.do('pad dpdown', 'pad a')
        copy.sees('"Player Options"')
        check('d. the host asks to watch', copy.to('Watch Next Round: '), copy)
        copy.do('pad a')
        copy.sees('> Watch Next Round: Yes|> Watch Next Round: On')
        copy.do('pad start')
        check('d. START: the bots play and the host watches', copy.logs('net: config applied: stage 27', 60) and
              copy.logs('Watcher watches from the next round'), copy)
        time.sleep(3)
        copy.mark = len(copy.log())
        copy.net('lobby')
        check('d. back in the lobby: one of them watching', copy.sees(r'"Lobby \(2 of \d, 1 watching\)" tab START: .*Watcher, [^;]*, PC, Host, watching', 0, 60), copy)
        check('d. its pages are a watcher\'s too', copy.to('You: '), copy)
        copy.do('pad a')
        copy.sees('"Player Options"')
        check('d. a line asks to play', copy.to('Play Next Round: No'), copy)
        copy.do('pad a')
        check('d. asked', copy.sees('> Play Next Round: Yes'), copy)
        copy.do('pad b')
        check('d. and the table says so', copy.sees(r'"Lobby[^"]*" .*Watcher, [^;]*, PC, Host, will play'), copy)
        copy.do('pad start')
        check('d. START: the host plays', copy.logs('Watcher stops watching and plays the next round', 60), copy)

    copies = []

    def alone():
        """one after the other: there are two ports for a host on one computer (NET_PORT_GAME), and Host has the first"""
        for name, play, extra in (('Solo', mouse, ''), ('Two', split, ''), ('Watcher', watcher, 'MpBotMode=2\nMpBotCount=2\n')):
            copy = hosted(name, extra)
            play(copy)
            copy.stop()

    try:
        host = hosted('Host')
        with ThreadPoolExecutor(2) as pool:
            for job in [pool.submit(pair, host), pool.submit(alone)]:
                job.result()
    finally:
        for copy in copies:
            copy.stop()
            kill_copies(copy.folder)
    cut = {l for copy in copies for l in re.findall(r"folder: a (?:foot line|row's name) does not fit: .*", copy.log())}
    check('every hint and every row\'s name fits the page', not cut, None) or print('     ' + '; '.join(sorted(cut)))
    if failed:
        print(f'FAIL: {len(failed)} of the lobby\'s pages: {root}')
        return 1
    print('PASS: the pre-match lobby\'s pages by pad, keys, mouse and finger, for a host, a guest and two at one screen')
    return 0


if __name__ == '__main__':
    sys.exit(main())
