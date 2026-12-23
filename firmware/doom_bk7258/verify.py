from pathlib import Path
import hashlib,sys
build=Path(sys.argv[1])
dest=build.parent
image=(build/'package/all-app.bin').read_bytes()
reference=Path(__file__).resolve().parents[1]/'picocalc_bk7258/release/board-2.4/all-app.bin'
prior=reference.read_bytes()
assert hashlib.sha256(prior).hexdigest()=='5336cdcf36aaf1dcefe11f1efbb15a8f91192ad12d857d1b393d0b009c3ccbe7'
assert image[:0x165000]==prior[:0x165000]
assert 0x165000<len(image)<=0x286000
ap=image[0x165000:]
app=(build/'bk7258_ap/app.bin').read_bytes()
assert b''.join(ap[k:k+32] for k in range(0,len(ap),34))[:len(app)]==app
assert b'ROBOMON BK7258 / DOOM' in app
symbols=(build/'bk7258_ap/app.nm').read_text()
for fn in ['game_tick','pc_lcd_indexed','load_wad','G_DoPlayDemo','pc_keyboard_read','pc_run',
           'queue_frame','bk_spi_dma_write_bytes','rm_stream_push','bk_i2s_init_without_gpio','bk_i2s_start',
           'game_sound','mix_one','mix_output','bk_pm_module_vote_cpu_freq']:
    assert ' T '+fn in symbols or ' t '+fn in symbols,fn
assert (dest/'assets.bin').stat().st_size+0x400000<0x640000
assert (dest/'tables.bin').read_bytes()==(Path(__file__).parent/'out/picocalc/ap/tables.bin').read_bytes()
print('PASS AP packaging, boot and CP match board 2.4, assets disjoint')
print('all',hex(len(image)),hashlib.sha256(image).hexdigest())
(dest/'game-ap.bin').write_bytes(ap)
print('AP',hex(len(ap)),hashlib.sha256(ap).hexdigest())
