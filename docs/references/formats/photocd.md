Kodak Photo CD (Base Resolution) Platform-Agnostic Parser

1. Overview

This specification defines the requirements for implementing a lightweight, platform-agnostic, standalone Kodak Photo CD (.pcd) file decoder. The implementation must rely strictly on standard, self-contained logic without external system or library dependencies, ensuring seamless integration into any operating system (DOS, embedded, modern desktop, or web-assembly) under a permissive MIT License.
Compressed resolutions (4Base/16Base) requiring complex Huffman trees are explicitly excluded from this specification. The target scope is strictly the uncompressed Base resolution.

2. File Format & Offset Layout

A Kodak Photo CD file houses multiple hierarchical resolutions within a single binary file. The target data payload is stored at a static, uncompressed location.
• Header Target Verification: The ASCII string PCD_IPI is located at byte offset 2048 (0x000800).
• Base Image Resolution: 768 × 512 pixels.
• Target Payload Offset: Exactly 0x030000 bytes from the start of the file.

3. Data Structure & Planar Layout

Starting at offset 0x030000, data is arranged sequentially in separate planar components rather than interleaved pixels.
+-------------------------------------------------------+

|  Y Plane (Luminance)                                  |
|  Size: 768 x 512 = 393,216 bytes                      |
+-------------------------------------------------------+

|  C1 Plane (Chrominance 1)                             |
|  Size: 384 x 256 = 98,304 bytes (2:1 Downsampled)     |
+-------------------------------------------------------+

|  C2 Plane (Chrominance 2)                             |
|  Size: 384 x 256 = 98,304 bytes (2:1 Downsampled)     |
+-------------------------------------------------------+
Total Raw Block Size = 589,824 bytes

Chroma Downsampling Details

The Chrominance channels (C₁ and C₂) are downsampled 2:1 both horizontally and vertically. For any given full-resolution pixel coordinate (X, Y) where 0 ≤ X < 768 and 0 ≤ Y < 512:
• The luminance (Y) byte index is: Y * 768 + X
• The corresponding chrominance (C₁, C₂) byte index is: (Y / 2) * 384 + (X / 2) (using integer division)

4. Color Space Conversion (PhotoYCC to RGB)

The decoder must translate Kodak's proprietary PhotoYCC color space into standard linear RGB.

Chroma Zero-Points

The chrominance bytes are offset in the file format. Before matrix multiplication, shift the raw byte values by subtracting their midpoints:
• C₁ Adjusted = C₁ - 137
• C₂ Adjusted = C₂ - 156

Transformation Equations

Convert the values using the following constants:
\(R=0.981\cdot Y+1.315\cdot (C_{2}-156)\)
\(G=0.981\cdot Y-0.311\cdot (C_{1}-137)-0.669\cdot (C_{2}-156)\)
\(B=0.981\cdot Y+1.601\cdot (C_{1}-137)\)

Value Clamping

The resulting color channels must be cast or rounded to 8-bit unsigned integers. Values below 0 must clamp to 0. Values above 255 must clamp to 255.

5. Implementation & Architecture Requirements


Memory Agnosticism

The parsing agent must support two distinct structural strategies depending on target hardware constraints:
1. Buffered Strategy (For Modern or High-RAM Environments): The agent reads the entire 589,824-byte block from offset 0x030000 into a continuous buffer, processes the matrix transformations, and writes out a flat interleaved RGB pixel array ([R, G, B, R, G, B...]).
2. Streaming Strategy (For Low-Memory or Embedded Environments): The agent reads from the stream on demand. To decode a single line Y, the agent seeks to the specific offset for line Y's chunk of the Y plane, and calculates the exact file pointers required to read the matching C₁ and C₂ rows.

Computational Optimizations

• The implementation should provide an optional fixed-point integer math fallback (e.g., bit-shifting fractions by 8 or 10 bits) for target platforms lacking an FPU or efficient floating-point compilation.

6. Verification & Acceptance Criteria

• The output must be completely free of GPL dependencies.
• The logic must not import operating-system-specific files, display window routines, or external platform APIs.
• Output pixels must match standard RGB layouts without artificial color shifts or clipped highlights.
Would you like the code agent to output the decoded RGB array into a standard, self-contained cross-platform image container like an uncompressed TGA or BMP, or simply pass a raw byte array pointer back to your main application loop?
