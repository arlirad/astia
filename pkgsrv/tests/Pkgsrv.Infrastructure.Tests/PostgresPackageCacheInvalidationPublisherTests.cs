using System.Diagnostics;
using Microsoft.Extensions.Logging;
using Pkgsrv.Application.Interfaces.Caching;
using Pkgsrv.Infrastructure.Caching.Postgres;

namespace Pkgsrv.Infrastructure.Tests;

public sealed class PostgresPackageCacheInvalidationPublisherTests
{
    private static readonly PackageCacheInvalidation Invalidation =
        PackageCacheInvalidation.ForPackage(
            Pkgsrv.Domain.Packages.PackageKey.Create("widget", "1.2.3"));

    [Fact]
    public async Task CallerCancellationReturnsAsCancellationWithoutTimeoutInterpretation()
    {
        var started = new TaskCompletionSource(
            TaskCreationOptions.RunContinuationsAsynchronously);
        var transport = new DelegateTransport(async (_, cancellationToken) =>
        {
            started.TrySetResult();
            await Task.Delay(Timeout.InfiniteTimeSpan, cancellationToken);
        });
        var logger = new RecordingLogger();
        var publisher = new PostgresPackageCacheInvalidationPublisher(
            transport,
            TimeSpan.FromSeconds(30),
            logger);
        using var cancellation = new CancellationTokenSource();
        var stopwatch = Stopwatch.StartNew();

        var publish = publisher.PublishAsync(Invalidation, cancellation.Token);
        await started.Task.WaitAsync(TimeSpan.FromSeconds(5));
        cancellation.Cancel();

        var exception = await Assert.ThrowsAnyAsync<OperationCanceledException>(
            () => publish);

        stopwatch.Stop();
        Assert.IsNotType<PackageCacheInvalidationPublishTimeoutException>(exception);
        Assert.True(stopwatch.Elapsed < TimeSpan.FromSeconds(5));
        Assert.Equal(1, transport.Attempts);
        Assert.Empty(logger.Entries);
    }

    [Fact]
    public async Task PublishDeadlineRetriesOnceThenSurfacesDistinctTimeout()
    {
        var transport = new DelegateTransport(
            (_, cancellationToken) =>
                Task.Delay(Timeout.InfiniteTimeSpan, cancellationToken));
        var logger = new RecordingLogger();
        var publisher = new PostgresPackageCacheInvalidationPublisher(
            transport,
            TimeSpan.FromMilliseconds(50),
            logger);
        var stopwatch = Stopwatch.StartNew();

        var exception = await Assert.ThrowsAsync<PackageCacheInvalidationPublishTimeoutException>(
            () => publisher.PublishAsync(Invalidation, CancellationToken.None));

        stopwatch.Stop();
        Assert.IsNotAssignableFrom<OperationCanceledException>(exception);
        Assert.Equal(2, exception.Attempts);
        Assert.Equal(2, transport.Attempts);
        Assert.True(stopwatch.Elapsed < TimeSpan.FromSeconds(5));
        Assert.Equal(2, logger.Entries.Count(entry => entry.Level == LogLevel.Warning));
        Assert.Contains(
            "retrying once",
            logger.Entries[0].Message,
            StringComparison.OrdinalIgnoreCase);
        Assert.Contains(
            "stale cache",
            logger.Entries[0].Message,
            StringComparison.OrdinalIgnoreCase);
        Assert.Contains(
            "stale cache",
            logger.Entries[1].Message,
            StringComparison.OrdinalIgnoreCase);
    }

    [Fact]
    public async Task RetryAfterTimeoutCompletesWithoutSurfacingTimeout()
    {
        var transport = new DelegateTransport(async (attempt, cancellationToken) =>
        {
            if (attempt == 1)
            {
                await Task.Delay(Timeout.InfiniteTimeSpan, cancellationToken);
            }
        });
        var logger = new RecordingLogger();
        var publisher = new PostgresPackageCacheInvalidationPublisher(
            transport,
            TimeSpan.FromMilliseconds(50),
            logger);

        await publisher.PublishAsync(Invalidation, CancellationToken.None);

        Assert.Equal(2, transport.Attempts);
        Assert.Equal(2, transport.Payloads.Count);
        Assert.All(
            transport.Payloads,
            payload => Assert.Equal(
                PostgresPackageCacheInvalidationChannel.Serialize(Invalidation),
                payload));
        Assert.Single(logger.Entries);
        Assert.Contains(
            "retrying once",
            logger.Entries[0].Message,
            StringComparison.OrdinalIgnoreCase);
    }

    private sealed class DelegateTransport : IPackageCacheInvalidationPublishTransport
    {
        private readonly Func<int, CancellationToken, Task> _publish;
        private readonly List<string> _payloads = new();
        private int _attempts;

        public DelegateTransport(Func<int, CancellationToken, Task> publish)
        {
            _publish = publish;
        }

        public int Attempts => Volatile.Read(ref _attempts);

        public IReadOnlyList<string> Payloads => _payloads;

        public Task PublishAsync(string payload, CancellationToken cancellationToken)
        {
            _payloads.Add(payload);
            return _publish(Interlocked.Increment(ref _attempts), cancellationToken);
        }
    }

    private sealed class RecordingLogger
        : ILogger<PostgresPackageCacheInvalidationPublisher>
    {
        public List<(LogLevel Level, string Message)> Entries { get; } = new();

        public IDisposable? BeginScope<TState>(TState state)
            where TState : notnull =>
            null;

        public bool IsEnabled(LogLevel logLevel) => true;

        public void Log<TState>(
            LogLevel logLevel,
            EventId eventId,
            TState state,
            Exception? exception,
            Func<TState, Exception?, string> formatter) =>
            Entries.Add((logLevel, formatter(state, exception)));
    }
}
