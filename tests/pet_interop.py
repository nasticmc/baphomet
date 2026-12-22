"""Run with three local checkouts as arguments, DX, RX and Aquarium."""
import runpy, pathlib, subprocess, sys, tempfile
dx, rx, aq = (pathlib.Path(p).resolve() for p in sys.argv[1:])
src = dx / 'examples/companion_radio'
h = (src/'MyMesh.h').read_text()
cpp = (src/'MyMesh.cpp').read_text()
start = cpp.index('  if (text && strncmp(text,"LFG1|",5)==0)')
handler = cpp[start:cpp.index('#endif',start)]
with tempfile.TemporaryDirectory() as tmp:
    path=pathlib.Path(tmp)
    modern = (src/'LoRaFishCommit.h').exists()
    if modern:
        # Reuse DX's native radio mocks and real queue, retry and return handlers.
        harness = runpy.run_path(str(dx/'test/ui/check_dx_handlers.py'))
        (path/'dx.h').write_text(''.join(harness[k] for k in
            ('pre', 'structs', 'globals', 'receive', 'methods')) + """
MyMesh peer;
ContactInfo from;
std::string response;
void dxReceive(const char* text) {
  if (peer.contacts.empty()) peer.contacts.push_back(from);
  peer.sent.clear();
  peer.receive(from, text);
  peer.serviceLoRaFishGuestReturn();
  response = peer.sent.empty() ? "" : peer.sent.back();
}
""")
    else:
        (path/'dx.h').write_text(h[h.index('struct LoRaGotchiDXHomeState'):h.index('extern LoRaGotchiDXHomeState')] + '''
LoRaGotchiDXHomeState loragotchiDXHome;
LoRaGotchiDXGuestState loragotchiDXGuest;
bool loragotchiDXLocalColorCapable=true,loragotchiDXReturnedFromMonochrome=false;
uint8_t loragotchiDXLocalColorIndex=3;
void loragotchiDXSave(){}
struct Log {void printf(const char*,...){} void println(const char*){} } Serial;
struct Contact {char name[32]="EastMesh";} from;
struct Clock {uint32_t getCurrentTime(){return 1;}} fakeClock;
Clock* getRTCClock(){return &fakeClock;}
std::string response;
int sendMessage(Contact,uint32_t,int,const char* text,uint32_t&,uint32_t&){response=text;return 1;}
void dxReceive(const char* text){
''' + handler + '}')
    sys.path.insert(0,str(aq))
    from tank.client import Client
    from tank.store import Store

    class Wire:
        def send(self,data):
            proc.stdin.write(bytes([len(data)])+data)
            proc.stdin.flush()
        def receive(self,timeout):
            return proc.stdout.read(proc.stdout.read(1)[0])

    for mode in ('M','C'):
        subprocess.run(['g++','-std=c++17','-I'+tmp,'-Isrc/helpers/ui','-I'+str(rx/'examples/companion_radio'),
                        *(['-I'+str(dx),'-DMODERN_DX','-DLORAGOTCHI_WATER_EDITION=1'] if modern else []),
                        *(['-DPET_COLOR'] if mode=='C' else []),'tests/pet_interop.cpp','-o',str(path/'test')],check=True)
        with subprocess.Popen([str(path/'test')],stdin=subprocess.PIPE,stdout=subprocess.PIPE) as proc:
            database=path/(mode+'.sqlite')
            store=Store(database)
            client=Client(Wire(),store,token=123)
            assert client.connect()['storage_ok']
            assert client.poll() and client.poll() and not client.poll()
            store.close()
            proc.stdin.close()
            assert proc.wait(timeout=5)==0
        store=Store(database)
        snap,=store.roster()
        assert (snap.mode,snap.stage,snap.body,snap.name,snap.fish_id)==(mode,2,4,'Serenity',42)
        assert store.db.execute("SELECT status FROM returns").fetchone()[0]=='delivery-confirmed'
        store.close()
        print(mode,'DX both directions, Aquarium roster and return confirmation passed')
