using Npgsql;

namespace Pkgsrv.Infrastructure.Caching.Postgres;

internal interface IPackageCacheInvalidationPublishTransport
{
    Task PublishAsync(string payload, CancellationToken cancellationToken);
}

internal sealed class PostgresPackageCacheInvalidationPublishTransport
    : IPackageCacheInvalidationPublishTransport
{
    private readonly NpgsqlDataSource _dataSource;

    public PostgresPackageCacheInvalidationPublishTransport(NpgsqlDataSource dataSource)
    {
        ArgumentNullException.ThrowIfNull(dataSource);
        _dataSource = dataSource;
    }

    public async Task PublishAsync(string payload, CancellationToken cancellationToken)
    {
        await using var connection = await _dataSource
            .OpenConnectionAsync(cancellationToken)
            .ConfigureAwait(false);
        await using var command = new NpgsqlCommand(
            PostgresPackageCacheInvalidationChannel.NotifyCommand,
            connection);
        command.Parameters.AddWithValue(
            "channel",
            PostgresPackageCacheInvalidationChannel.ChannelName);
        command.Parameters.AddWithValue("payload", payload);

        await command.ExecuteNonQueryAsync(cancellationToken).ConfigureAwait(false);
    }
}
