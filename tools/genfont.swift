// tools/genfont.swift — 一次性工具：把系统等宽字体渲染成 8x16 点阵
//
// 用法：
//   swiftc -O tools/genfont.swift -o /tmp/genfont
//   /tmp/genfont > drivers/font8x16.h 2> /tmp/font_debug.txt
//
// 只生成 ASCII 32..126，共 95 个字形，每个 16 字节。
// 这不是 OS 的一部分，只是构建前生成静态资源。

import Foundation
import CoreGraphics
import CoreText

let W = 8
let H = 16
let firstCode: UInt8 = 32
let lastCode: UInt8 = 126
let fontSize: CGFloat = 13.0

func stderrWrite(_ s: String) {
    FileHandle.standardError.write((s + "\n").data(using: .utf8)!)
}

let font = CTFontCreateWithName("Menlo" as CFString, fontSize, nil)
let ascent = CTFontGetAscent(font)
let descent = CTFontGetDescent(font)
// 垂直居中：上下留白均分
let baseline = (CGFloat(H) - (ascent + descent)) / 2.0 + descent

let colorSpace = CGColorSpaceCreateDeviceRGB()
let bytesPerRow = W * 4
let count = bytesPerRow * H
let buffer = UnsafeMutablePointer<UInt8>.allocate(capacity: count)
defer { buffer.deallocate() }

var glyphs: [[UInt8]] = []

for code in firstCode...lastCode {
    buffer.initialize(repeating: 0, count: count)

    guard let ctx = CGContext(data: UnsafeMutableRawPointer(buffer),
                              width: W, height: H,
                              bitsPerComponent: 8, bytesPerRow: bytesPerRow,
                              space: colorSpace,
                              bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else {
        fatalError("cannot create context")
    }

    ctx.setFillColor(red: 0, green: 0, blue: 0, alpha: 1)
    ctx.fill(CGRect(x: 0, y: 0, width: CGFloat(W), height: CGFloat(H)))
    ctx.setFillColor(red: 1, green: 1, blue: 1, alpha: 1)
    ctx.setTextDrawingMode(.fill)
    ctx.setShouldAntialias(true)

    var ch = UniChar(code)
    var glyph = CGGlyph(0)
    if CTFontGetGlyphsForCharacters(font, &ch, &glyph, 1), glyph != 0 {
        var position = CGPoint(x: 0, y: baseline)
        CTFontDrawGlyphs(font, &glyph, &position, 1, ctx)
    }
    ctx.flush()

    // 已确认 buffer 第 0 行就是图像顶部
    var rows = [UInt8](repeating: 0, count: H)
    for y in 0..<H {
        var bits: UInt8 = 0
        for x in 0..<W {
            let r = buffer[(y * W + x) * 4]
            if r > 127 {
                bits |= UInt8(1 << (7 - x))
            }
        }
        rows[y] = bits
    }
    glyphs.append(rows)
}

// 调试：打印 A 和 L 的点阵
for (index, rows) in glyphs.enumerated() {
    let code = firstCode + UInt8(index)
    guard code == 76 || code == 65 else { continue }
    stderrWrite("glyph \(code)")
    for row in rows {
        var line = ""
        for bit in 0..<W {
            line += (row & UInt8(1 << (7 - bit))) != 0 ? "#" : "."
        }
        stderrWrite(line)
    }
}

// 输出头文件
print("/*")
print(" * drivers/font8x16.h — 8x16 点阵字模，ASCII 32..126")
print(" * 由 tools/genfont.swift 生成（Menlo 13px），不要手改。")
print(" *")
print(" * 索引：font8x16[c - 32][row]，row 0 是字形顶部")
print(" * 位序：bit7 是最左像素，bit0 是最右像素")
print(" */")
print("#ifndef FONT8X16_H")
print("#define FONT8X16_H")
print("")
print("#include <stdint.h>")
print("")
print("static const uint8_t font8x16[95][16] = {")
for (index, rows) in glyphs.enumerated() {
    let code = firstCode + UInt8(index)
    let label: String
    if code == 32 {
        label = "space"
    } else {
        label = String(Character(UnicodeScalar(code)))
    }
    let bytes = rows.map { String(format: "0x%02X", $0) }.joined(separator: ", ")
    print("    { \(bytes) }, /* \(code) \(label) */")
}
print("};")
print("")
print("#endif")
