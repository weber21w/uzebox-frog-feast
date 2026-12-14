"""Publish the immutable, emulator-verified ROM on the UzeNet deployment host."""
from pathlib import Path
import hashlib,json,os,sqlite3,sys
sys.path.insert(0,'/opt/uzenet/uzenet-api')
from account_store import AccountStore
from app import UzeNetApplication

base=Path(__file__).resolve().parent
blob=(base/'FRGFEAST.uze').read_bytes()
evidence=json.loads((base/'rollback-validation.json').read_text())
digest=hashlib.sha256(blob).hexdigest()
assert digest==evidence['rom_sha256']=='5a52c270ef566e4a327300771f0ab41a0bb42a5b53d268f080e89b2516aabe74'
assert evidence['release_tests'] and evidence['rollback_window']==4
# START carries the compatibility fingerprint in its four little-endian build bytes.
build=int.from_bytes(bytes([107,147,45,137]),'little')
assert b'FRGFEAST'+bytes([107,147,45,137]) in blob[512:]
UzeNetApplication._validate_uze_blob(blob)
UzeNetApplication._validate_uzenet_release_identity(blob,'FRGFEAST',build)
store=AccountStore.__new__(AccountStore);store.database_path='/var/lib/uzenet/accounts.db'
old=store.get_official_rom_by_room_id('FRGFEAST',include_unpublished=True)
if old:
 assert old['sha256']==digest and old['published'],'Existing different release requires review'
 result=old
else:
 with store.connect() as db:
  actor=db.execute("SELECT u.id FROM users u JOIN account_founders f ON f.user_id=u.id WHERE u.display_name='D3thAdd3r'").fetchone()
  assert actor
 backup=base/'accounts-before-publication.db'
 assert not backup.exists()
 with sqlite3.connect(store.database_path) as db,sqlite3.connect(backup) as target:db.backup(target)
 backup.chmod(0o600)
 roms=Path('/var/lib/uzenet/roms');target=roms/('frogfeast-'+digest+'.uze')
 with target.open('xb') as output:output.write(blob)
 target.chmod(0o640);owner=roms.stat();os.chown(target,owner.st_uid,owner.st_gid)
 result=store.create_official_rom(actor[0],'FRGFEAST',build,'FrogFeast','Rollback 2026-10-23',
  'Frog-catching action with local play and two-player UzeNet rollback multiplayer.',
  'Exact emulator-tested ROM. Choose UZENET on both consoles with matching ROMs. Online play requires SPI RAM and custom UzeNet UART v4 firmware; local play does not require SPI RAM. Four-frame rollback, two-frame input delay and scanline blanking during replay. B cancels matchmaking, A retries, Start+Select quits a match. Paired emulator repair/quit tests passed; a full match passed before the final teardown-only fix. Physical hardware and public web-emulator multiplayer are not yet verified. Tight memory: 10 bytes application flash free and 229 bytes gross stack headroom. Legacy ROM has no UZROMID1 marker; catalog build records its existing network compatibility fingerprint.',
  'FRGFEAST.UZE',target.name,len(blob),digest,'local-deploy')
report={k:result[k] for k in ('id','room_rom_id','title','build','sha256','published')}
(base/'publication.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report))
