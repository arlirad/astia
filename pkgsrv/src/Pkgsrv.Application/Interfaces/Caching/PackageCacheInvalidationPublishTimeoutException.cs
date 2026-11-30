namespace Pkgsrv.Application.Interfaces.Caching;

public sealed class PackageCacheInvalidationPublishTimeoutException : TimeoutException
{
    public PackageCacheInvalidationPublishTimeoutException(
        string message,
        int attempts,
        Exception innerException)
        : base(message, innerException)
    {
        Attempts = attempts;
    }

    public int Attempts { get; }
}
