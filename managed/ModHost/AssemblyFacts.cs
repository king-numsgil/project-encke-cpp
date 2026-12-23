using System.Reflection;
using System.Reflection.Metadata;
using System.Reflection.PortableExecutable;

namespace Encke.ModHost;

/// <summary>What a DLL says of itself, read without loading it.</summary>
/// <param name="Name">The assembly's name.</param>
/// <param name="Version">Its version.</param>
/// <param name="References">The version of each assembly it was compiled against, by name.</param>
internal sealed record AssemblyFacts(string Name, SemVersion Version, IReadOnlyDictionary<string, SemVersion> References)
{
    /// <exception cref="IOException">The file cannot be read.</exception>
    /// <exception cref="BadImageFormatException">It is not a .NET assembly.</exception>
    public static AssemblyFacts Read(string path)
    {
        using FileStream file = File.OpenRead(path);
        using var image = new PEReader(file);
        if (!image.HasMetadata)
        {
            throw new BadImageFormatException("it is not a .NET assembly");
        }

        MetadataReader metadata = image.GetMetadataReader();
        var references = new SortedDictionary<string, SemVersion>(StringComparer.Ordinal);
        foreach (AssemblyReferenceHandle handle in metadata.AssemblyReferences)
        {
            AssemblyName reference = metadata.GetAssemblyReference(handle).GetAssemblyName();
            references[reference.Name!] = SemVersion.From(reference.Version!);
        }
        AssemblyName own = metadata.GetAssemblyDefinition().GetAssemblyName();
        return new AssemblyFacts(own.Name!, SemVersion.From(own.Version!), references);
    }
}
