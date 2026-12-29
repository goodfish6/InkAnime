"""Fit a 3x3 stroke predictor and export its quantized TFLite weights."""

from pathlib import Path

import numpy as np
import flatbuffers
import tflite as tf

ROOT = Path(__file__).resolve().parents[1]
HIDDEN = 16
def dataset(rng, n):
    # Step edges and narrow strokes, with known center-line coverage.
    y, x = np.mgrid[-1:2,-1:2].reshape(2,9)
    angle = rng.uniform(0, np.pi*2, (n,1))
    center = rng.uniform(-1.7,1.7,(n,1))
    d = x*np.cos(angle) + y*np.sin(angle) - center
    stroke = rng.random((n,1)) < .32
    mask = np.clip(.5 + np.where(stroke, .55-abs(d), d)*1.8, 0, 1)
    contrast = rng.uniform(0, .88, (n,1))
    base = rng.random((n,1))*(1-contrast)
    v = base + contrast*np.where(stroke,1-mask,mask)
    v += rng.normal(0,.023,(n,9))
    v = np.rint(v.clip(0,.996)*256)/256

    # Visible strokes only. Weight by contrast across opposite sides
    # or a dark central trough. Suppress boundaries outside this patch.
    sides = np.abs(v[:,[0,1,2,3]] - v[:,[8,7,6,5]])
    strength = np.maximum(sides.mean(1), v.mean(1)-v[:,4])
    visible = np.clip((strength-.035)*5,0,1)[:,None]
    return v-.5, visible * (.55+.45*np.clip((1.4-abs(center))*1.6,0,1))


def train():
    rng = np.random.default_rng(704)
    w1 = rng.normal(0, .6, (9, HIDDEN))
    b1 = rng.uniform(-.45, .45, HIDDEN)
    w2 = rng.normal(0, .15, (HIDDEN, 1))
    b2 = np.zeros(1)
    params = [w1, b1, w2, b2]
    moments = [np.zeros_like(p) for p in params]
    variances = [np.zeros_like(p) for p in params]
    for step in range(4200):
        x, expected = dataset(rng, 256)
        h = np.clip(x @ w1 + b1, 0, 1.99)
        delta = (h @ w2 + b2 - expected) / len(x)
        upstream = (delta @ w2.T) * ((h > 0) & (h < 1.99))
        gradients = [x.T @ upstream, upstream.sum(0), h.T @ delta, delta.sum(0)]
        for param, first, second, grad in zip(params, moments, variances, gradients):
            first *= .9
            first += .1 * grad
            second *= .999
            second += .001 * grad ** 2
            param -= (.003 if step < 3300 else .0007) * first / (np.sqrt(second) + 1e-8)
            np.clip(param, -1.98, 1.98, out=param)
    return params


def export_tflite(weights):
    builder = flatbuffers.Builder(4096)

    def integers(values):
        return builder.CreateNumpyVector(np.array(values, dtype=np.int32))

    def offsets(values):
        builder.StartVector(4, len(values), 4)
        for value in reversed(values):
            builder.PrependUOffsetTRelative(value)
        return builder.EndVector()

    buffers = []
    for value in [None, *weights]:
        data = builder.CreateByteVector(value.tobytes()) if value is not None else None
        tf.BufferStart(builder)
        if data:
            tf.BufferAddData(builder, data)
        buffers.append(tf.BufferEnd(builder))

    specs = [
        ("luma_patch", [1, 9], 0, 256, 0),
        ("w1", [HIDDEN, 9], 1, 64, 0),
        ("b1", [HIDDEN], 2, 256 * 64, 0),
        ("relu", [1, HIDDEN], 0, 128, -128),
        ("w2", [1, HIDDEN], 3, 64, 0),
        ("b2", [1], 4, 128 * 64, 0),
        ("line_alpha", [1, 1], 0, 256, -128),
    ]
    tensors = []
    for name, dims, buf, denominator, zero in specs:
        label = builder.CreateString(name)
        shape = integers(dims)
        scale = builder.CreateNumpyVector(np.array([1 / denominator], dtype=np.float32))
        zp = builder.CreateNumpyVector(np.array([zero], dtype=np.int64))
        tf.QuantizationParametersStart(builder)
        tf.QuantizationParametersAddScale(builder, scale)
        tf.QuantizationParametersAddZeroPoint(builder, zp)
        quant = tf.QuantizationParametersEnd(builder)
        tf.TensorStart(builder)
        tf.TensorAddName(builder, label)
        tf.TensorAddShape(builder, shape)
        tf.TensorAddType(builder, tf.TensorType.INT32 if buf in (2, 4) else tf.TensorType.INT8)
        tf.TensorAddBuffer(builder, buf)
        tf.TensorAddQuantization(builder, quant)
        tensors.append(tf.TensorEnd(builder))
    ops = []
    for first in [0, 3]:
        ins = integers([first, first + 1, first + 2])
        outs = integers([first + 3])
        tf.FullyConnectedOptionsStart(builder)
        if first == 0:
            tf.FullyConnectedOptionsAddFusedActivationFunction(builder, tf.ActivationFunctionType.RELU)
        options = tf.FullyConnectedOptionsEnd(builder)
        tf.OperatorStart(builder)
        tf.OperatorAddInputs(builder, ins)
        tf.OperatorAddOutputs(builder, outs)
        tf.OperatorAddBuiltinOptionsType(builder, tf.BuiltinOptions.FullyConnectedOptions)
        tf.OperatorAddBuiltinOptions(builder, options)
        ops.append(tf.OperatorEnd(builder))
    tensor_ids, op_ids = offsets(tensors), offsets(ops)
    inputs, outputs = integers([0]), integers([6])
    name = builder.CreateString("InkAnime")
    tf.SubGraphStart(builder)
    tf.SubGraphAddName(builder, name)
    tf.SubGraphAddInputs(builder, inputs)
    tf.SubGraphAddOutputs(builder, outputs)
    tf.SubGraphAddOperators(builder, op_ids)
    tf.SubGraphAddTensors(builder, tensor_ids)
    graphs = offsets([tf.SubGraphEnd(builder)])
    tf.OperatorCodeStart(builder)
    tf.OperatorCodeAddVersion(builder, 4)
    tf.OperatorCodeAddDeprecatedBuiltinCode(builder, tf.BuiltinOperator.FULLY_CONNECTED)
    tf.OperatorCodeAddBuiltinCode(builder, tf.BuiltinOperator.FULLY_CONNECTED)
    codes = offsets([tf.OperatorCodeEnd(builder)])
    buffer_ids = offsets(buffers)
    tf.ModelStart(builder)
    tf.ModelAddVersion(builder, 3)
    tf.ModelAddSubgraphs(builder, graphs)
    tf.ModelAddOperatorCodes(builder, codes)
    tf.ModelAddBuffers(builder, buffer_ids)
    builder.Finish(tf.ModelEnd(builder), file_identifier=b"TFL3")
    return bytes(builder.Output())


def main():
    w1, b1, w2, b2 = train()
    quant = [np.rint(w1.T * 64).astype('i1'), np.rint(b1 * 16384).astype('<i4'),
             np.rint(w2.T * 64).astype('i1'), np.rint(b2 * 8192).astype('<i4')]
    binary = export_tflite(quant)
    (ROOT / "InkAnime.tflite").write_bytes(binary)
    model = tf.Model.GetRootAsModel(binary, 0)
    assert model.Subgraphs(0).OperatorsLength() == 2
    lines = ["#pragma once", "#include <stdint.h>", "namespace AnimeModel {",
             f"constexpr int kHidden = {HIDDEN};", f"constexpr int kFileBytes = {len(binary)};"]
    for i, name in enumerate(["W1", "B1", "W2", "B2"], 1):
        data = model.Buffers(i).DataAsNumpy().tobytes()
        assert data == quant[i - 1].tobytes()
        values = np.frombuffer(data, dtype=quant[i - 1].dtype)
        kind = "int32_t" if name.startswith("B") else "int8_t"
        lines.append(f"constexpr {kind} k{name}[] = {{")
        for offset in range(0, len(values), 12):
            lines.append("    " + ", ".join(map(str, values[offset:offset + 12])) + ",")
        lines.append("};")
    lines.append("}")
    (ROOT / "InkAnime" / "model_data.h").write_text("\n".join(lines) + "\n", encoding="utf8")
    x, ref = dataset(np.random.default_rng(123), 20000)
    x = np.rint(x*256).astype(np.int32)
    ref *= 256
    floating = np.clip(np.clip(x / 256 @ w1 + b1, 0, 1.99) @ w2 + b2,0,255/256) * 256
    a, b, c, d = quant
    hidden = np.clip((x @ a.T + b + 64) >> 7, 0, 255)
    rendered = np.clip((hidden @ c.T + d + 16) >> 5, 0, 255)
    print("TFLite bytes", len(binary), "float MAE", np.abs(ref - floating).mean(),
          "int8 MAE", np.abs(ref - rendered).mean())


if __name__ == "__main__":
    main()
