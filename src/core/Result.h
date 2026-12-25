/// @file Result.h
/// Error handling vocabulary shared by every module.
#pragma once

#include <QString>

#include <expected>
#include <utility>

namespace zshmgr {

/// Broad failure families, so callers can react without parsing messages.
enum class ErrorCode {
    InvalidArgument, ///< The caller or the user supplied an unacceptable value.
    NotFound,        ///< A file, key or program does not exist.
    Io,              ///< A file system operation failed.
    Locked,          ///< Another process holds the configuration lock.
    Process,         ///< A child process failed to start or returned an error.
    Timeout,         ///< A child process did not finish in time.
    Format,          ///< Input data is malformed or unsupported.
    Integrity,       ///< A checksum or safety verification failed.
};

/// Failure description. `message` is suitable for end users; `details` holds
/// technical context such as the standard error of a child process.
struct Error
{
    ErrorCode code{ErrorCode::InvalidArgument};
    QString message;
    QString details{};

    /// Returns the message followed by the details, when there are any.
    [[nodiscard]] QString fullText() const
    {
        return details.isEmpty() ? message : message + QStringLiteral("\n\n") + details;
    }
};

/// Value of type T, or an Error. The project does not throw for expected failures.
template <typename T>
using Result = std::expected<T, Error>;

/// Outcome of an operation that yields no value.
using Status = Result<void>;

/// Builds the error alternative of a Result.
[[nodiscard]] inline std::unexpected<Error> fail(ErrorCode code, QString message,
                                                 QString details = {})
{
    return std::unexpected(Error{code, std::move(message), std::move(details)});
}

} // namespace zshmgr
