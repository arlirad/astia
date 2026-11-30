using Microsoft.Extensions.Logging;
using Npgsql;
using Pkgsrv.Application.Interfaces.Caching;

namespace Pkgsrv.Infrastructure.Caching.Postgres;

public sealed class PostgresPackageCacheInvalidationPublisher
    : IPackageCacheInvalidationPublisher
{
    private static readonly TimeSpan DefaultPublishTimeout = TimeSpan.FromSeconds(2);
    private const int MaximumAttempts = 2;

    private readonly IPackageCacheInvalidationPublishTransport _transport;
    private readonly TimeSpan _publishTimeout;
    private readonly ILogger<PostgresPackageCacheInvalidationPublisher> _logger;

    public PostgresPackageCacheInvalidationPublisher(
        NpgsqlDataSource dataSource,
        ILogger<PostgresPackageCacheInvalidationPublisher> logger)
        : this(
            new PostgresPackageCacheInvalidationPublishTransport(dataSource),
            DefaultPublishTimeout,
            logger)
    {
    }

    internal PostgresPackageCacheInvalidationPublisher(
        IPackageCacheInvalidationPublishTransport transport,
        TimeSpan publishTimeout,
        ILogger<PostgresPackageCacheInvalidationPublisher> logger)
    {
        ArgumentNullException.ThrowIfNull(transport);
        ArgumentNullException.ThrowIfNull(logger);

        if (publishTimeout <= TimeSpan.Zero)
        {
            throw new ArgumentOutOfRangeException(
                nameof(publishTimeout),
                "Publish timeout must be positive.");
        }

        _transport = transport;
        _publishTimeout = publishTimeout;
        _logger = logger;
    }

    public async Task PublishAsync(
        PackageCacheInvalidation invalidation,
        CancellationToken cancellationToken)
    {
        var payload = PostgresPackageCacheInvalidationChannel.Serialize(invalidation);

        for (var attempt = 1; ; attempt++)
        {
            try
            {
                await PublishOnceAsync(payload, cancellationToken).ConfigureAwait(false);
                return;
            }
            catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
            {
                throw;
            }
            catch (OperationCanceledException exception)
            {
                if (attempt < MaximumAttempts)
                {
                    _logger.LogWarning(
                        exception,
                        "Package cache invalidation publish timed out after {TimeoutMilliseconds} ms; retrying once. Other instances may serve stale cache entries until the retry succeeds.",
                        _publishTimeout.TotalMilliseconds);
                    continue;
                }

                _logger.LogWarning(
                    exception,
                    "Package cache invalidation publish timed out after {Attempts} attempts ({TimeoutMilliseconds} ms each); other instances may serve stale cache entries until their cache TTL expires.",
                    attempt,
                    _publishTimeout.TotalMilliseconds);

                throw new PackageCacheInvalidationPublishTimeoutException(
                    "Package cache invalidation publication timed out; other instances may serve stale cache entries until their cache TTL expires.",
                    attempt,
                    exception);
            }
        }
    }

    private async Task PublishOnceAsync(string payload, CancellationToken cancellationToken)
    {
        using var timeoutSource =
            CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
        timeoutSource.CancelAfter(_publishTimeout);

        await _transport
            .PublishAsync(payload, timeoutSource.Token)
            .ConfigureAwait(false);
    }
}
