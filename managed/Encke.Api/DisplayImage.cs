using System.Buffers.Binary;

namespace Encke;

/// <summary>
/// A picture for pages to draw, from <see cref="Displays.LoadImage"/>. It is good for the game
/// that began when it was loaded.
/// </summary>
public sealed class DisplayImage
{
    /// <summary>The most texels a picture can have across, and up.</summary>
    internal const int MostTexels = 4096;

    internal DisplayImage(int number, int width, int height)
    {
        Number = number;
        Width = width;
        Height = height;
    }

    /// <summary>What the engine knows it by.</summary>
    internal int Number { get; }

    /// <summary>How many texels it is across. With <see cref="Height"/>, for its proportions: a display has units of its own.</summary>
    public int Width { get; }

    /// <summary>How many texels it is high.</summary>
    public int Height { get; }

    /// <summary>Reads how large a PNG or JPG is from its first bytes, without decoding it.</summary>
    /// <param name="path">The file.</param>
    /// <returns>Its texels across and up, or null if it is neither.</returns>
    internal static (int Width, int Height)? SizeOf(string path)
    {
        using var reader = new BinaryReader(File.OpenRead(path));
        try
        {
            ushort first = Big(reader);
            return first switch
            {
                0x8950 => Png(reader),
                0xFFD8 => Jpg(reader),
                _ => null,
            };
        }
        catch (EndOfStreamException)
        {
            return null;
        }
    }

    // The header's length, its name and the two sizes follow the rest of the signature.
    private static (int, int)? Png(BinaryReader reader)
    {
        if (!reader.ReadBytes(6).AsSpan().SequenceEqual("NG\r\n\u001a\n"u8))
        {
            return null;
        }
        reader.ReadUInt32();
        return reader.ReadBytes(4).AsSpan().SequenceEqual("IHDR"u8)
            ? (BinaryPrimitives.ReverseEndianness(reader.ReadInt32()), BinaryPrimitives.ReverseEndianness(reader.ReadInt32()))
            : null;
    }

    // Segments, one after another, until the one that starts a frame: FFC0 to FFCF, but
    // for three that are something else.
    private static (int, int)? Jpg(BinaryReader reader)
    {
        while (true)
        {
            ushort marker = Big(reader);
            if (marker < 0xFF01)
            {
                return null;
            }
            ushort length = Big(reader);
            if (marker is >= 0xFFC0 and <= 0xFFCF and not (0xFFC4 or 0xFFC8 or 0xFFCC))
            {
                reader.ReadByte();
                ushort height = Big(reader);
                return (Big(reader), height);
            }
            reader.BaseStream.Seek(Math.Max(0, length - 2), SeekOrigin.Current);
        }
    }

    private static ushort Big(BinaryReader reader) => BinaryPrimitives.ReverseEndianness(reader.ReadUInt16());
}
