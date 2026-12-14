"""CUzeBox JSON debug API; adapted from Gauntlet/tools/check_emulator.py."""
import json,socket,time
class Api:
    def __init__(self,port,skip_frontend=True):
        self.sock=socket.create_connection(('127.0.0.1',port),timeout=3)
        self.sock.settimeout(15);self.stream=self.sock.makefile('rb')
        self.hello=json.loads(self.stream.readline())
        self.frontend_skip=None;self.boot_pc=None
    def command(self,command):
        if command.startswith('WRITE_MEM SRAM '):
            parts=command.split();address=int(parts[2])&4095;data=parts[3:]
            if address+len(data)>4096:
                n=4096-address
                self.command(f'WRITE_MEM SRAM {address} '+' '.join(data[:n]))
                return self.command('WRITE_MEM SRAM 0 '+' '.join(data[n:]))
        self.sock.sendall((command+'\n').encode())
        result=json.loads(self.stream.readline())
        if not result.get('ok'):raise RuntimeError((command,result))
        if command.startswith('LOAD_ROM ') and self.frontend_skip is not None:
            if self.boot_pc is not None:
                self.command(f'RUN_TO {self.boot_pc}');self.wait()
            self.command(f'WRITE_MEM SRAM {self.frontend_skip} 0')
        return result
    def combat_boot(self,symbols):
        """Isolate combat fixtures; selection itself is exercised separately."""
        if 'walk_frontend' not in symbols:return
        # The streaming boot gate precedes SD loading now; it may already have
        # executed before the debugger connects. Restart paused deterministically.
        self.command('LOAD_ROM WAIT '+self.command('GET_ROM_INFO')['path'])
        self.frontend_skip=symbols['game_campaign']&4095
        self.boot_pc=symbols['walk_frontend']//2
        self.command(f'RUN_TO {self.boot_pc}');self.wait()
        self.command(f'WRITE_MEM SRAM {self.frontend_skip} 0')
    def commands(self,commands):
        """Pipeline bounded read batches; CUzeBox queues replies in 64 KiB."""
        self.sock.sendall(('\n'.join(commands)+'\n').encode())
        results=[json.loads(self.stream.readline()) for _ in commands]
        for command,result in zip(commands,results):
            if not result.get('ok'):raise RuntimeError((command,result))
        return results
    def wait(self):
        end=time.monotonic()+45
        while time.monotonic()<end:
            state=self.command('GET_STATE')
            if state['paused']:return
            time.sleep(.02)
        raise TimeoutError('Emulator did not pause')
    def frames(self,n):
        self.command(f'RUN_FRAMES {n}');self.wait()
    def memory(self,region,address,size):
        if region=='SRAM':
            address &= 4095
            if address+size>4096:
                n=4096-address
                return self.memory(region,address,n)+self.memory(region,0,size-n)
        result=bytearray()
        while len(result)<size:
            chunks=range(len(result),min(size,len(result)+8*256),256)
            for response in self.commands([f'READ_MEM {region} {address+p} {min(256,size-p)}' for p in chunks]):
                if not response['values']:raise RuntimeError('Empty memory response')
                result.extend(response['values'])
        return bytes(result)
    def screenshot(self,path):
        info=self.command('SCREENSHOT_CAPTURE');data=bytearray()
        while len(data)<info['size']:
            chunks=range(len(data),min(info['size'],len(data)+3*4096),4096)
            for response in self.commands([f'SCREENSHOT_READ {p} 4096' for p in chunks]):
                data.extend(response['values'])
        # CUzeBox emits uncompressed PNGs. Keep the same pixels without
        # filling the workspace with megabytes per diagnostic screenshot.
        try:
            from PIL import Image
            from io import BytesIO
            with Image.open(BytesIO(data)) as im:im.save(path,format='PNG',optimize=True)
        except ImportError:path.write_bytes(data)
        self.command('SCREENSHOT_CLEAR')
    def close(self):
        self.stream.close();self.sock.close()
