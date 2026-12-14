"""Publish the exact validated FrogFeast UI/video release on the deployment host."""
from pathlib import Path
import hashlib,json,os,sqlite3,sys
base=Path(__file__).resolve().parent
meta=json.loads((base/'manifest.json').read_text())
blob=(base/'FRGFEAST.uze').read_bytes()
digest=hashlib.sha256(blob).hexdigest()
assert digest==meta['rom_sha256'] and len(blob)==meta['size']
assert meta['paired_network_retested'] and meta['lobby_video_passed']
build=meta['build']
assert b'FRGFEAST'+build.to_bytes(4,'little') in blob[512:]
sys.path.insert(0,'/opt/uzenet/uzenet-api')
from account_store import AccountStore
from app import UzeNetApplication
UzeNetApplication._validate_uze_blob(blob)
UzeNetApplication._validate_uzenet_release_identity(blob,'FRGFEAST',build)
store=AccountStore.__new__(AccountStore);store.database_path='/var/lib/uzenet/accounts.db'
old=store.get_official_rom_by_room_id('FRGFEAST',include_unpublished=True)
assert old['sha256']==meta['previous_sha256'] and old['published']
assert build>old['build']
backup=base/'backup';backup.mkdir(mode=0o700,exist_ok=False)
(backup/'previous.json').write_text(json.dumps(old,default=str))
with sqlite3.connect(store.database_path) as db,sqlite3.connect(str(backup/'accounts.db')) as target:db.backup(target)
(backup/'accounts.db').chmod(0o600)
with store.connect() as db:
    others=[tuple(row) for row in db.execute('SELECT id,title,build,sha256 FROM official_roms WHERE id!=? ORDER BY id',(old['id'],))]
    actor=db.execute("SELECT u.id FROM users u JOIN account_founders f ON f.user_id=u.id WHERE u.display_name='D3thAdd3r'").fetchone();assert actor
roms=Path('/var/lib/uzenet/roms');target=roms/('frogfeast-'+digest+'.uze')
with target.open('xb') as output:output.write(blob)
target.chmod(0o640);owner=roms.stat();os.chown(target,owner.st_uid,owner.st_gid)
notes=('Fixes whole-picture flicker when entering UZENET by keeping video interrupts enabled during UART flow control. '
       'Credits now appear in a fading startup intro; the title fades in asynchronously and no longer has a CREDITS entry. '
       'Timer and scores move to the top row; visible height is 200 scanlines. '
       'Four-frame rollback and two-frame input delay remain; replay keeps the previous picture visible by default. '
       'Both players must use this release. Online play requires SPI RAM and custom UzeNet UART v4 firmware. '
       'Lobby video, intro/local-play, protocol/UART, and paired emulator rollback/quit checks passed. Physical hardware remains unverified.')
result=store.update_official_rom(actor[0],old['id'],'FRGFEAST',build,'FrogFeast','Video fix 2026-10-25',old['description'],notes,'FRGFEAST.UZE',target.name,len(blob),digest,'local-deploy')
assert result['published']
with store.connect() as db:
    assert others==[tuple(row) for row in db.execute('SELECT id,title,build,sha256 FROM official_roms WHERE id!=? ORDER BY id',(old['id'],))]
report={k:result[k] for k in ('id','room_rom_id','title','build','sha256','published')}
(base/'publication.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report))
