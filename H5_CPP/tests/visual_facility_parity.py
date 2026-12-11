"""Compare native exported stamps with the original v4.1 Python generator.

Run visual_prototype_check <export-directory> first, then:
python visual_facility_parity.py <prototype-directory> <export-directory>
Python/Pillow/NumPy are verification dependencies only, never game dependencies.
"""
import sys
from pathlib import Path
import numpy as np

sys.path.insert(0,str(Path(sys.argv[1]).resolve()))
from world import facility_art

root=Path(sys.argv[2])
checked=0
for path in sorted(root.glob('*.rgba')):
    if '.scaled.' in path.name or '.rotated.' in path.name or '.angle' in path.name:
        continue
    for scale,suffix,angle in [(1.,'',0),(.42,'.scaled',0)]+[(.42,f'.angle{a}',a) for a in range(15,360,15)]:
        image,height=facility_art(path.stem,scale,angle)
        native=np.fromfile(path.with_suffix(suffix+'.rgba'),np.uint8).reshape(image.height,image.width,4)
        native_height=np.fromfile(path.with_suffix(suffix+'.height'),np.float32).reshape(image.height,image.width)
        np.testing.assert_array_equal(native,np.asarray(image),err_msg=f'{path.stem} scale={scale} RGBA')
        np.testing.assert_allclose(native_height,height,atol=1e-5,rtol=0,err_msg=f'{path.stem} scale={scale} height')
        checked+=1
assert checked==300, f'Expected 300 stamp cases, got {checked}'
print(f'PASS: {checked} native/reference stamp cases, exact RGBA and matching height')
def visual_hash(x,y,seed=17):
    n=(((x&0xffffffff)*1597334677)^((y&0xffffffff)*3812015801)^seed)&0xffffffff
    n=((n^(n>>16))*2246822519)&0xffffffff
    n=((n^(n>>13))*3266489917)&0xffffffff
    return (n^(n>>16))/4294967295
from PIL import Image
grid=np.array([[visual_hash(x,y) for x in range(8)] for y in range(8)],np.float32)
reference=np.asarray(Image.fromarray(grid).resize((32,24),Image.Resampling.BICUBIC))
native=np.fromfile(root/'noise.f32',np.float32).reshape(24,32)
# The infinite native world has no image-border clamping; compare full-support interior.
np.testing.assert_allclose(native[5:19,6:26],reference[5:19,6:26],atol=1e-7,rtol=0)
print('PASS: bicubic float noise matches Pillow in the full-support interior')
