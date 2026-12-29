"""Verify TFLite against the model's actual INT8 C++ execution and render examples."""
import json
import subprocess
from tempfile import TemporaryDirectory
from PIL import Image, ImageDraw, ImageFont
from train import ROOT, np, tf

model=tf.Model.GetRootAsModel((ROOT/'InkAnime.tflite').read_bytes(),0)
graph=model.Subgraphs(0)
assert graph.OperatorsLength()==2
project=json.loads((ROOT/'InkAnime.vlx').read_text())
for group in project['fileGroups'].values():
    for item in group:
        assert item['content']==(ROOT/'InkAnime'/item['name']).read_text()
app=ROOT/'.pio/build/seeed_xiao_esp32s3/firmware.bin'
if app.exists():
    assert app.read_bytes()==(ROOT/'InkAnime.merged.bin').read_bytes()[65536:]

def reference(gray):
    windows=np.lib.stride_tricks.sliding_window_view(np.pad(gray,1,mode='edge'),(3,3))
    values=windows.reshape(-1,9).astype(np.int32)-128
    for i in range(2):
        op=graph.Operators(i)
        assert model.OperatorCodes(op.OpcodeIndex()).BuiltinCode()==tf.BuiltinOperator.FULLY_CONNECTED
        x,w,b=[graph.Tensors(int(k)) for k in op.InputsAsNumpy()]
        y=graph.Tensors(op.Outputs(0))
        assert y.Quantization().ZeroPoint(0)==-128
        assert x.Quantization().ZeroPoint(0)==(0 if i==0 else -128)
        values=values-x.Quantization().ZeroPoint(0)
        weights=model.Buffers(w.Buffer()).DataAsNumpy().view('i1').reshape(w.ShapeAsNumpy())
        bias=model.Buffers(b.Buffer()).DataAsNumpy().view('<i4')
        scale=x.Quantization().Scale(0)*w.Quantization().Scale(0)
        assert scale==b.Quantization().Scale(0)
        values=(np.floor((values@weights.T+bias)*scale/y.Quantization().Scale(0)+.5)+y.Quantization().ZeroPoint(0)).clip(-128,127)
    return values.reshape(gray.shape)+128

sheet=Image.new('RGB',(1008,428),'#faf8f3');draw=ImageDraw.Draw(sheet)
try:
    font=ImageFont.truetype('C:/Windows/Fonts/msyh.ttc',18)
    labels=['原图','平涂色块','模型线稿','动漫合成']
except OSError:
    font=ImageFont.load_default();labels=['PHOTO','CEL','LINES','ANIME']
for k,label in enumerate(labels):draw.text((12+k*248,9),label,font=font,fill='#21253b')
with TemporaryDirectory() as tmp:
    exe=tmp+'/test.exe'
    subprocess.run(['g++','-O2','-std=c++11',str(ROOT/'tools/test.cpp'),'-o',exe],check=True)
    for j,name in enumerate(['turtle','park']):
        im=Image.open(ROOT/f'samples/{name}.jpg').convert('RGB').resize((160,120),Image.Resampling.BOX)
        rgb=np.asarray(im,dtype='<u2').transpose(2,0,1)
        ((rgb[0]>>3)<<11|(rgb[1]>>2)<<5|rgb[2]>>3).tofile(tmp+'/src')
        subprocess.run([exe,tmp+'/src',tmp+'/dst'],check=True)
        raw=np.fromfile(tmp+'/dst',dtype='u1').reshape(8,120,160)
        assert np.array_equal(reference(raw[6]),raw[7])
        print(name,'19200 matching line masks')
        images=[im]
        for values in raw[:6].view('<u2').reshape(3,120,160).astype('i4'):
            result=np.stack([(values>>11)*255//31,((values>>5)&63)*255//63,(values&31)*255//31],axis=-1)
            images.append(Image.fromarray(result.astype('u1')))
        for k,pic in enumerate(images):sheet.paste(pic.resize((240,180),Image.Resampling.BICUBIC),(12+k*248,44+j*190))
sheet.save(ROOT/'samples/preview.png')
