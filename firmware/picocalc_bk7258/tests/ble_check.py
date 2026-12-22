"""Check only an explicitly enabled RoboMon Pico service with a BLE host."""
import asyncio
from bleak import BleakClient, BleakScanner

UUID = '7258000{}-e153-4bb2-af13-526f626f4d6e'

async def main():
    found = await BleakScanner.discover(timeout=6,return_adv=True)
    targets = [dev for dev,adv in found.values() if adv.local_name == 'RoboMon Pico']
    if len(targets)!=1:
        raise SystemExit(f'Expected one RoboMon Pico advertisement, got {len(targets)}')
    async with BleakClient(targets[0],timeout=12) as dev:
        if not dev.services.get_service(UUID.format(1)):
            raise SystemExit('Missing expected RoboMon service')
        async def read():
            p=await dev.read_gatt_char(UUID.format(2))
            if len(p)!=12 or p[0]!=1 or p[1] not in (0,1) or p[10:]!=bytes([9,5]):
                raise SystemExit('Board or protocol mismatch')
            return p
        p=await read()
        print('PASS GATT read. WiFi state',p[2],'A2DP state',p[3],'valid battery',bool(p[5]))
        async def set_led(bit):
            await dev.write_gatt_char(UUID.format(3),bytes([bit]),response=True)
            if (await read())[1]!=bit:
                raise SystemExit('LED readback mismatch')
        try:
            await set_led(p[1]^1)
            await asyncio.sleep(.4)
        finally:
            await set_led(p[1])
        print('PASS BLE LED control and restore')

if __name__=='__main__':
    asyncio.run(main())
