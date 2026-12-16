"""Offline integration tests with tiny synthetic frames and a stub ELF symbol table."""
from contextlib import ExitStack
from functools import partial
import json
import os
from pathlib import Path
import struct
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from io import BytesIO

from PIL import Image

import audit
import ps2_proof
from ps2_proof import package, POLICY
from events import encode, LABELS, Log, PHASES, sha256
from media import digest


def append_call(records, method, params=None, **reply):
    """Append the response at the next private journal index."""
    i = len(records)+2
    records.append(dict(method=method,index=i,startNs=i,endNs=i,params=params or {},response=reply))


def append_read(records, label, frame, offset, raw):
    """Translate the fixture's relative offsets into absolute EE RAM addresses."""
    area = dict(memory_type='ee',address=audit.witness.RAM+offset,length=len(raw))
    append_call(records,'read_memory_batch',dict(ranges=[area]),state='frozen',
                consistency='frozen_boundary',
                boundary=dict(runtime_generation=label,stop_epoch='f1',memory_mapping_epoch='f1',clocks=[dict(domain='pcsx2.frame',value=frame)]),
                reads=[dict(area,sha256=sha256(raw).hexdigest())])


def fixture(root, label, start):
    """Create one deterministic launch and its two instruction stops."""
    folder = root/label
    (folder/'frames').mkdir(parents=True)
    log = Log(root, start, label)
    records = []

    call = partial(append_call,records)
    read = partial(append_read,records,label)

    variant = '00' if label.startswith('A') else '01'
    path = (root/variant/'game.iso').as_posix()
    if path[1:3] == ':/':
        path = '/mnt/'+path[0].lower()+path[2:]
    params = dict(system='ps2',content_path=path)
    call('bootstrap')
    call('launch_plan',params)
    boundary = dict(boundary='pre_first_instruction',controlled=True,entry_boundary_active=True,
                    generation=label,real_time_clock=dict(mode='fixed'))
    call('launch',dict(params,start_frozen=True,sound=False,display=True),launch_id=label,connected=True,
         adapter='pcsx2',launch_start=boundary)
    status = dict(runtime_instance=dict(launch_id=label,content=path,start_frozen=True))
    call('status',**status,frame=0,state='frozen',launch_start=boundary)
    call('debug',dict(operation='describe'))
    for frame, buttons in enumerate(start['inputs'],1):
        call('debug',dict(operation='set_input',arguments=dict(buttons=buttons)),
             buttons=buttons,mode='persistent' if buttons else 'native',override_engaged=bool(buttons),port=0)
        if frame in (2,4):
            phase = PHASES[(frame-2)//2]
            pc, code = symbols(None, audit.witness.MENU if frame == 2 else audit.witness.SCENE)
            request = dict(kind='exec',start=pc,end=pc,pause_on_hit=True,memory_type='ee')
            call('set_breakpoint',request,id=frame,**request)
            call('step',dict(unit='frames',count=1,cpu='main'),state='frozen',status='interrupted',reason='external_pause_or_debugger_stop',advanced=0)
            obj = audit.witness.RAM+100
            call('poll_events',dropped=0,events=[dict(pc=pc,type='breakpoint_hit',kind='exec',address=pc,regs={'cpu.pc':pc,'cpu.a0':obj},breakpoint_id=frame)])
            call('get_state',dict(cpu='main'),state={'cpu.pc':pc,'cpu.a0':obj})
            read(frame-1,pc-audit.witness.RAM,code)
            log.pc(phase,frame-1,pc,pc,pc+len(code))
            log.code(phase,frame-1,sha256(code).hexdigest(),sha256(code).hexdigest(),len(code))
            call('clear_breakpoint',dict(id=frame),cleared=frame)
        call('step',dict(unit='frames',count=1,cpu='main'),status='completed',reason='requested_count',advanced=1,state='frozen')
        file = folder/'frames'/f'{frame:04}.png'
        Image.new('RGB',(240,180),(frame%16*12,0,int(variant)*10)).save(file)
        log.step(frame,buttons,digest(file))
        if frame > 3 and frame != len(start['inputs']):
            continue
        phase = 'menu' if frame <= 2 else 'scene'
        raw = struct.pack('<d',frame) if phase=='menu' else struct.pack('<I',frame)
        value = frame*1000000 if phase=='menu' else frame
        address = 500 if phase=='menu' else 600
        field,delta = (8,448) if phase=='menu' else (68,4)
        read(frame,100+field,(audit.witness.RAM+address-delta).to_bytes(4,'little'))
        if phase=='scene':
            read(frame,140,(6).to_bytes(4,'little'))
        read(frame,address,raw)
        log.counter(phase,frame,value,audit.witness.RAM+address,raw)
    value = frame*(3 if variant=='00' else 5)+1
    read(frame,16,variant.encode())
    gain = 3 if variant=='00' else 5
    read(frame,200,f'REV 1  GAIN {gain}\0'.encode())
    raw = f'RESULT {value}\0'.encode()
    read(frame,50,raw)
    log.finish(frame,value,value,audit.witness.RAM+50,raw)
    for _ in range(6 if label=='A1' else 2):
        call('status',**status,frame=frame,state='frozen')
        read(frame,50,raw)
    call('stop',dict(launch_id=label),launch_id=label,stopped=True)
    (folder/'journal.jsonl').write_bytes(b''.join(map(encode,records)))
    return log


def symbols(path, symbol):
    """Identify the fixture ELF's menu, scene and version-specific result functions."""
    if symbol == audit.witness.PRESENT:
        return audit.witness.RAM+16, path.parent.name.encode()
    return audit.witness.RAM+(4 if symbol==audit.witness.MENU else 8), b'abcd'


def exchanges(root, start, logs):
    """Bind the simulated launches to a complete Code request and response sequence."""
    code = audit.code_server
    recording = code.recording(start,logs['A1'].data)
    (root/'recording.json').write_bytes(recording)
    rid = sha256(recording).hexdigest()
    count = len(start['inputs'])
    reqs = list(code.requests(audit.wsl(root),audit.wsl(root),rid,count))
    output = BytesIO()
    service = code.Service(root,start,root,BytesIO(b''.join(map(encode,reqs[:2]))),output)
    service.receive()
    for req in reqs[2:]:
        i = req['id']
        if i in (5,7,9,11):
            kind = code.REASONS[(i-5)//2]
            response = service.reply(req,dict(isError=True,content=[dict(type='text',text=kind)]))
            logs['A1'].reject(kind,count,req,response)
        else:
            label = 'A1' if i<=12 else LABELS[(i-11)//2]
            log = logs[label]
            value = dict(recording_id=rid,generation=label,frame=count,state='frozen',label=label,
                         image=log.frames[-1]['pngSha256'],result=log.data['result']['value'],
                         content=digest(service.paths[label[0]]),qualification=False)
            if i in (13,15,17):
                value['firstImage'] = 1 if label.startswith('B') else None
            response = service.reply(req,code.success(value))
            if 'firstImage' in value:
                log.rerun(count,req,response)
    (root/'code.jsonl').write_bytes(b''.join(encode(dict(request=req,response=json.loads(line)))
                                            for req,line in zip(reqs,output.getvalue().splitlines(),strict=True)))


class TestProof(unittest.TestCase):
    """Check a full private-to-public projection and fail closed on modified evidence."""
    steps = 4

    def setUp(self):
        """Bind each isolated fixture to matching test media and policy hashes."""
        stack = ExitStack()
        self.addCleanup(stack.close)
        lease = Path(os.environ['HELWORKS_SWEET_TEMP'])
        self.assertEqual(lease.parent,Path('C:/sweet-temp'))
        self.assertEqual(lease.resolve(strict=True),lease)
        self.root = root = Path(stack.enter_context(TemporaryDirectory(dir=lease)))
        stack.enter_context(patch.object(audit,'PAIR',root))
        stack.enter_context(patch.object(audit,'BUILDS',root))
        stack.enter_context(patch.object(audit.witness,'function',symbols))
        stack.enter_context(patch.object(audit.disc_package,'verify',return_value={}))
        (root/'pair.json').write_bytes(b'{}')
        for name in ('00','01'):
            (root/name).mkdir()
            (root/name/'helengine_ps2.elf').write_bytes(name.encode())
            (root/name/'game.iso').write_bytes(name.encode())
        start = dict(runId='test',firstFrame=0,recordedUtc='2026-12-16T00:00:00Z',fps=60,
                     inputs=[['cross'] if i in (2,4) else [] for i in range(1,self.steps+1)],
                     emulatorSha256=audit.ps2session.HOST, serverSha256=audit.ps2session.MCP,
                     contentSha256=digest(root/'00/game.iso'),
                     contentBSha256=digest(root/'01/game.iso'))
        (root/'manifest.json').write_bytes(encode(start))
        self.policy = json.loads(POLICY.read_bytes())
        self.policy.update(contentSha256=start['contentSha256'],contentBSha256=start['contentBSha256'],
                           pairSha256=digest(root/'pair.json'),routeSha256=sha256(encode(start['inputs'])).hexdigest())
        (root/'policy.json').write_bytes(encode(self.policy))
        stack.enter_context(patch.object(ps2_proof,'POLICY',root/'policy.json'))
        logs = {label:fixture(root,label,start) for label in LABELS}
        exchanges(root,start,logs)

    def test_projection_and_review(self):
        """Round-trip the presentation and reject a substituted receipt."""
        public = self.root/'public'
        result = package(self.root, public, False)
        self.assertEqual(result['checks'],43)
        self.assertEqual(package(self.root, public, True),result)
        self.assertEqual(package(self.root, public, False),result)
        old = digest(self.root/'bundle/receipt-full.json')
        with patch.object(ps2_proof,'video',side_effect=ValueError('encoding interrupted')):
            with self.assertRaisesRegex(ValueError,'encoding interrupted'):
                package(self.root,public,False)
        self.assertEqual(digest(self.root/'bundle/receipt-full.json'),old)
        for path in public.glob('*.json'):
            self.assertNotIn(b'sweet-temp',path.read_bytes())
            self.assertNotIn(b'beforeRaw',path.read_bytes())
        (public/'receipt.json').write_bytes(b'{}')
        with self.assertRaisesRegex(ValueError,'unexpected document'):
            package(self.root, public, True)

    def test_restore_after_install_error(self):
        """A failure to move the second output rolls the previous private and public files back."""
        private, public = self.root/'bundle', self.root/'public'
        work = self.root/'stage'
        (work/'bundle').mkdir(parents=True)
        for target, names in [(private,ps2_proof.PRIVATE), (public,ps2_proof.PUBLIC)]:
            target.mkdir()
            for name in names:
                (target/name).write_bytes(encode(dict(platform='ps2',feature='codeRerun')))
        with self.assertRaises(FileNotFoundError):
            ps2_proof.install(work,private,public)
        ps2_proof.approved_target(private,ps2_proof.PRIVATE)
        ps2_proof.approved_target(public,ps2_proof.PUBLIC)
        self.assertTrue((private/'receipt-full.json').is_file())
        self.assertTrue((public/'receipt.json').is_file())

    def test_bad_input_or_memory(self):
        """Detect a different controller, RAM read, process, PC or EE frame clock."""
        path = self.root/'B2/journal.jsonl'
        original = path.read_bytes()
        for key in ('override_engaged','sha256','launch_id','cpu.pc','frame'):
            entries = [json.loads(line) for line in original.splitlines()]
            for row in entries:
                target = row['response']
                if key == 'sha256' and 'reads' in target:
                    target = target['reads'][0]
                if key == 'cpu.pc' and row['method']=='get_state':
                    target = target['state']
                if key in target:
                    target[key] = 'changed'
                    break
            path.write_bytes(b''.join(map(encode,entries)))
            with self.subTest(key=key), self.assertRaises(ValueError):
                audit.audit(self.root,self.policy)

    def test_uncontrolled_boot(self):
        """The first instruction, fixed clock and active launch must describe the same stop."""
        path = self.root/'A1/journal.jsonl'
        entries = audit.rows(path)
        original = entries[3]['response']['launch_start']
        for changes in [dict(generation='A2'),dict(controlled=False),dict(entry_boundary_active=False),
                        dict(real_time_clock=dict(mode='host'))]:
            for index in (2,3):
                entries[index]['response']['launch_start'] = dict(original,**changes)
            path.write_bytes(b''.join(map(encode,entries)))
            with self.subTest(changes=changes), self.assertRaisesRegex(ValueError,'launch boundary'):
                audit.audit(self.root,self.policy)

    def test_unrelated_stop(self):
        """An external pause with no matching execution event cannot identify a function."""
        path = self.root/'A2/journal.jsonl'
        entries = audit.rows(path)
        stop = next(r for r in entries if r['method']=='poll_events')
        stop['response']['events'][0]['kind'] = 'read'
        path.write_bytes(b''.join(map(encode,entries)))
        with self.assertRaisesRegex(ValueError,'unbound breakpoint'):
            audit.audit(self.root,self.policy)

    def test_single_early_frame_difference(self):
        """A delayed boot transition must fail even when the endpoint and image count agree."""
        start = json.loads((self.root/'manifest.json').read_bytes())
        logs = {name:audit.replay(self.root/name,start) for name in LABELS}
        audit.identical_replays(logs)
        logs['A2'].frames[0]['pngSha256'] = logs['A2'].frames[1]['pngSha256']
        with self.assertRaisesRegex(ValueError,'A replay image mismatch at frame 1'):
            audit.identical_replays(logs)

    def test_changed_log(self):
        """Prevent a failed observation from being presented as a pass."""
        path = self.root/'A1/events.jsonl'
        path.write_bytes(path.read_bytes().replace(b'"ok": true',b'"ok": false',1))
        with self.assertRaisesRegex(ValueError,'events or observations'):
            audit.audit(self.root,self.policy)

    def test_changed_rpc(self):
        """Detect replacement of a refusal, status, or replay acknowledgement."""
        path = self.root/'code.jsonl'
        original = path.read_bytes()
        for index, key in ((4,'content'),(5,'structuredContent'),(12,'structuredContent')):
            records = [json.loads(row) for row in original.splitlines()]
            records[index]['response']['result'][key] = None
            path.write_bytes(b''.join(map(encode,records)))
            with self.subTest(index=index), self.assertRaises(ValueError):
                audit.audit(self.root,self.policy)

    def test_missing_png(self):
        """Reject even one missing frame in a repeated launch."""
        path = self.root/'A2/frames/0001.png'
        path.rename(path.with_suffix('.other'))
        with self.assertRaisesRegex(ValueError,'PNG sequence'):
            audit.audit(self.root,self.policy)

    def test_changed_recording(self):
        """Bind the replay identifier to the original inputs and A1 frames."""
        (self.root/'recording.json').write_bytes(b'{}')
        with self.assertRaisesRegex(ValueError,'recording mismatch'):
            audit.audit(self.root,self.policy)

if __name__ == '__main__':
    unittest.main()
