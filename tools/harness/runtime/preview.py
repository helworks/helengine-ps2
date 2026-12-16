"""Run edited PS2 discs in a private PCSX2, reusing a compatible menu checkpoint."""
from contextlib import ExitStack
import json
import os
from pathlib import Path
import re
import sys
from time import perf_counter

from edits import changes, locate, fingerprint
from ps2session import cold, digest, require, sha
from presentation import Presentation, image
from witness import Witness, _extract, SCENE, PRESENT

BASE = Path(os.environ['HELWORKS_SWEET_TEMP'])
START, END = 773, 790


class Observation:
    """Read the scene via a0 at its first Update after the last menu input."""

    def pc(self,phase,frame,pc,start,end):
        self.hit = frame
        self.pc_address = pc

    def code(self,phase,frame,expected,actual,length):
        require(expected==actual and length>0,'wrong scene function')

    def capture(self,phase,registers):
        self.scene = registers['cpu.a0'] & 0xffffffff

    def observe(self,g,view,update):
        w = Witness(g,self,self.capture)
        w.arm('scene',*update)
        while g.frame<END and w.armed:
            w.step()
        w.close()
        if g.frame<END:
            g.step(END-g.frame)
        g.status()
        require(w.u32(self.scene+40)==6,'Code scene was not reached')
        tick = w.u32(w.u32(self.scene+68)+4)
        held,seen = w.hud(self.scene)
        match = re.fullmatch('REV 1  GAIN ([0-9]+)',held)
        require(tick>0 and match,'invalid Code display')
        return dict(tick=tick,gain=int(match[1]),result=int(seen[7:]),registers=g.registers()['state'],
                    rgb=image(*view.rgb(code=True))['rgb'],pc=self.pc_address,hit=self.hit)


class Menu:
    """Keep the original disc mounted. Changes affect only the stopped guest's code."""

    def __init__(self,stack,disc,expected,original,locations,keep):
        self.g = g = stack.enter_context(cold(disc,expected,disc.parent/'cold',preview=True,checkpoint=True))
        self.view = Presentation(g.pid)
        stack.callback(self.view.close)
        self.view.place(0)
        self.original,self.expected,self.locations = original,expected,locations
        self.slot = Path.home()/f'menu-{g.pid}.p2s'
        g.input([])
        g.step(730)
        g.input(['cross'])
        g.step(5)
        g.input([])
        g.step(15)
        g.input(['cross'])
        g.step(5)
        g.input([])
        g.step(START-755)
        g.status()
        # PCSX2 changes EE scheduling on save. Issue the same save on controls, never a restore.
        self.regs = g.registers()['state']
        saved = g.call('save_state',dict(path=str(self.slot)))
        require(saved['status']=='completed' and saved['state']=='frozen' and saved['saved']==str(self.slot)
                and saved['content_binding']['binding']['content']['digest']==expected,'unbound state')
        if keep:
            self.anchor = digest(self.slot)
        else:
            self.slot.unlink()

    def restore(self,edits):
        g = self.g
        require(digest(self.slot)==self.anchor,'checkpoint changed')
        loaded = g.call('load_state',dict(path=str(self.slot)))
        require(loaded['status']=='completed' and loaded['state']=='frozen' and loaded['loaded']==str(self.slot)
                and g.call('status')['frame']==START,'restore failed')
        g.frame = START
        g.status()
        require(g.registers()['state']==self.regs,'wrong restored CPU')
        for address,old,new in edits:
            require(g.read(address,len(old))==old,'unexpected MIPS code')
            result = g.call('write_memory',dict(memory_type='ee',address=address,hex=new.hex()))
            require(result['written']==result['input_bytes']==len(new) and result['input_sha256']==sha(new)
                    and g.read(address,len(new))==new,'patch readback failed')


def play(stack,menus,run,index,expected,fresh):
    """Use a new cold session for each distinct layout, keeping at most two on the private display."""
    require(re.fullmatch('[a-zA-Z0-9][a-zA-Z0-9_-]{0,63}',run) and type(index) is int and index>=0
            and type(fresh) is bool,'bad request')
    folder = BASE/run/f'{index:02d}'
    disc,elf = folder/'game.iso',folder/'helengine_ps2.elf'
    original = disc.read_bytes()
    require(sha(original)==expected,'disc receipt mismatch')
    binary = elf.read_bytes()
    update = _extract(binary,SCENE)
    address,code = _extract(binary,PRESENT)
    gain_addr,gain = _extract(binary,'_ZN21HarnessSceneComponent8CodeGainE',1)
    require(len(gain)==4,'wrong gain size')
    locations = locate(original,binary,[(address,len(code),True),(gain_addr,len(gain),False)])
    for offset,addr,size in locations:
        require(original[offset:offset+size]==(code if addr==address else gain),'disc and ELF disagree')
    key = fingerprint(original,locations),tuple(locations)
    menu = None if fresh else menus.get(key)
    edits = changes(menu.original,original,locations) if menu else None
    begin = perf_counter()
    with ExitStack() as once:
        if edits is None:
            keep = not fresh and key not in menus and len(menus)<2
            menu = Menu(stack if keep else once,disc,expected,original,locations,keep)
            if keep:
                menus[key] = menu
            mode = 'cold'
        else:
            menu.restore(edits)
            mode = 'checkpoint'
        g = menu.g
        require(g.read(address,len(code))==code and g.read(gain_addr,4)==gain,'wrong PresentCode bytes')
        menu.view.place(1100 if len(menus)>1 and menu is list(menus.values())[1] else 0)
        ready = perf_counter()
        state = Observation().observe(g,menu.view,update)
        require(digest(disc)==expected,'disc changed during replay')
        return dict(mode=mode,iso=expected,mounted=menu.expected,start=START if edits is not None else 0,
                    end=g.frame,routeFrame=g.frame,patchBytes=sum(len(e[1]) for e in edits or []),
                    session=g.generation,state=state,restore_s=ready-begin,replay_s=perf_counter()-ready)


if __name__=='__main__':
    with ExitStack() as sessions:
        cache = {}
        print('ready',flush=True)
        for line in sys.stdin:
            print(json.dumps(play(sessions,cache,*json.loads(line))),flush=True)
