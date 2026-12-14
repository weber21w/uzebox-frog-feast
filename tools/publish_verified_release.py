#!/usr/bin/env python3
"""On the UzeNet deployment host, publish an exact paired-emulator-tested UZE.

Run with deployment permissions and stage package_rom.py beside this script.
Requires the expected prior catalog digest; retains the prior release and takes
a private database backup before updating only the FRGFEAST catalog entry.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import sqlite3
import sys
from package_rom import verify


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rom', type=Path, required=True)
    parser.add_argument('--evidence', type=Path, required=True)
    parser.add_argument('--previous-sha256', required=True)
    parser.add_argument('--build', type=int, required=True)
    parser.add_argument('--network-build', type=int, help='Legacy START fingerprint, when different from the monotonic catalog revision')
    parser.add_argument('--version', default='Multiplayer verified 2026-12-14')
    parser.add_argument('--notes-file', type=Path)
    args = parser.parse_args()
    blob = args.rom.read_bytes()
    digest = hashlib.sha256(blob).hexdigest()
    verify(args.rom)
    evidence = json.loads(args.evidence.read_text())
    for name in ('rollback_quit', 'full_round'):
        report = evidence[name]
        assert report['passed'] and report['rom_sha256'] == digest
        assert report['skew'] and all(int(p['bad_r1']) == int(p['bad_video']) == 0 for p in report['peers'])
    assert evidence['full_round']['full_round'] and evidence['full_round']['matched_checkpoints'] >= 5400
    network_build=args.build if args.network_build is None else args.network_build
    assert b'FRGFEAST'+network_build.to_bytes(4, 'little') in blob[512:512+61440]
    sys.path.insert(0, '/opt/uzenet/uzenet-api')
    from account_store import AccountStore
    from app import UzeNetApplication
    UzeNetApplication._validate_uze_blob(blob)
    # Legacy games may lack UZROMID1; their checked START fingerprint above
    # supplies the actual Room compatibility build without altering the ROM.
    UzeNetApplication._validate_uzenet_release_identity(blob, 'FRGFEAST', args.build)
    store = AccountStore.__new__(AccountStore)
    store.database_path = '/var/lib/uzenet/accounts.db'
    old = store.get_official_rom_by_room_id('FRGFEAST', include_unpublished=True)
    assert old and old['published'] and old['sha256'] == args.previous_sha256
    with store.connect() as db:
        maximum = db.execute('SELECT MAX(build) FROM official_rom_releases WHERE rom_id=?', (old['id'],)).fetchone()[0]
        actor = db.execute("SELECT u.id FROM users u JOIN account_founders f ON f.user_id=u.id WHERE u.display_name='D3thAdd3r'").fetchone()
    assert actor and args.build > max(old['build'], maximum or 0)
    backup = Path('/var/backups/uzenet/releases')/('frogfeast-'+digest[:16])
    backup.mkdir(mode=0o700, parents=True, exist_ok=False)
    (backup/'previous.json').write_text(json.dumps(old, default=str, indent=2)+'\n')
    (backup/'validation.json').write_text(json.dumps(evidence, indent=2)+'\n')
    with sqlite3.connect(store.database_path) as db, sqlite3.connect(str(backup/'accounts.db')) as target:
        db.backup(target)
    (backup/'accounts.db').chmod(0o600)
    roms = Path('/var/lib/uzenet/roms')
    target = roms/('frogfeast-'+digest+'.uze')
    with target.open('xb') as output:
        output.write(blob); output.flush(); os.fsync(output.fileno())
    target.chmod(0o640)
    owner = roms.stat(); os.chown(target, owner.st_uid, owner.st_gid)
    full = evidence['full_round']
    restores = sum(int(p['restores']) for p in full['peers'])
    notes = (
        'Single padded UZE; all graphics, music and sounds are embedded and no separate SD data files are needed. '
        'Verified the exact download with two real AVR emulator cores, production UART v4 endpoint, '
        'SPI RAM, mutual TLS and a private UDP Room using the Bone Shakers provisioning fixture. '
        f'A full 90-second scoring match matched {full["matched_checkpoints"]} confirmed checkpoints '
        f'and exercised {restores} rollback restores; round-menu quit and a separate Start+Select quit passed. '
        'Both seats completed terminal agreement with clean video and AVR zero-register checks. '
        'Online play requires custom UzeNet UART v4 ESP firmware, saved Room provisioning, SPI RAM, '
        'and identical ROMs. Physical hardware and public-Room gameplay remain untested.'
    )
    if args.notes_file:
        notes=args.notes_file.read_text()
    result = store.update_official_rom(
        actor[0], old['id'], 'FRGFEAST', args.build, old['title'],
        args.version, old['description'], notes,
        'FRGFEAST.UZE', target.name, len(blob), digest, 'local-deploy')
    assert result['published'] and result['sha256'] == digest
    assert any(r['sha256'] == args.previous_sha256 for r in store.list_official_rom_releases(old['id']))
    print(json.dumps({k: result[k] for k in ('id', 'room_rom_id', 'build', 'sha256', 'published', 'file_size')}, indent=2))


if __name__ == '__main__':
    main()
