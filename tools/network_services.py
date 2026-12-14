"""Compatibility adapter for the emulator's private Room test harness.

Keep production services unchanged: link the current audit helper and use the
OpenSSL 1.1-compatible peer-certificate spelling in the test server build.
"""
import uzenet_local
from pathlib import Path
original_run=uzenet_local.run
def run(*arguments):
    if any(str(a).endswith('room-server-local.c') for a in arguments):
        identity=next(Path(a) for a in arguments if str(a).endswith('uzenet-identity-client.c'))
        audit=identity.parent.parent/'uzenet-audit/native.c'
        arguments=list(arguments)
        arguments.insert(1,'-DSSL_get1_peer_certificate=SSL_get_peer_certificate')
        if audit.exists() and not any(str(a).endswith('uzenet-audit/native.c') for a in arguments):
            arguments.insert(1,str(audit))
    return original_run(*arguments)
uzenet_local.run=run
LocalNetwork=uzenet_local.LocalNetwork
