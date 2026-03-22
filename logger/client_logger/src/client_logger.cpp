#include <string>
#include <sstream>
#include <algorithm>
#include <utility>
#include <ctime>
#include <iomanip>
#include <stdexcept>
#include "../include/client_logger.h"

std::unordered_map<std::string, std::pair<size_t, std::ofstream>> client_logger::refcounted_stream::_global_streams;

namespace
{

std::tm utc_tm_now()
{
    const std::time_t now = std::time(nullptr);
    std::tm utc_tm{};
#if defined(_WIN32)
    gmtime_s(&utc_tm, &now);
#else
    gmtime_r(&now, &utc_tm);
#endif
    return utc_tm;
}

std::string utc_date_string()
{
    const std::tm tm = utc_tm_now();
    std::ostringstream out;
    out << std::put_time(&tm, "%d.%m.%Y");
    return out.str();
}

std::string utc_time_string()
{
    const std::tm tm = utc_tm_now();
    std::ostringstream out;
    out << std::put_time(&tm, "%H:%M:%S");
    return out.str();
}

}


logger& client_logger::log(
    const std::string &text,
    logger::severity severity) &
{
    auto configured_streams = _output_streams.find(severity);
    if (configured_streams == _output_streams.end())
    {
        return *this;
    }

    const std::string formatted = make_format(text, severity);

    if (configured_streams->second.second)
    {
        std::cout << formatted << std::endl;
    }

    for (auto &stream: configured_streams->second.first)
    {
        stream.open();
        if (stream._stream.second != nullptr)
        {
            *(stream._stream.second) << formatted << std::endl;
        }
    }

    return *this;
}

std::string client_logger::make_format(const std::string &message, severity sev) const
{
    std::string result;
    result.reserve(_format.size() + message.size());

    for (size_t i = 0; i < _format.size(); ++i)
    {
        if (_format[i] != '%')
        {
            result.push_back(_format[i]);
            continue;
        }

        if (i + 1 >= _format.size())
        {
            result.push_back('%');
            continue;
        }

        const flag format_flag = char_to_flag(_format[i + 1]);
        switch (format_flag)
        {
            case flag::DATE:
                result += utc_date_string();
                break;
            case flag::TIME:
                result += utc_time_string();
                break;
            case flag::SEVERITY:
                result += logger::severity_to_string(sev);
                break;
            case flag::MESSAGE:
                result += message;
                break;
            case flag::NO_FLAG:
                result.push_back('%');
                result.push_back(_format[i + 1]);
                break;
        }

        ++i;
    }

    return result;
}

client_logger::client_logger(
        const std::unordered_map<logger::severity, std::pair<std::forward_list<refcounted_stream>, bool>> &streams,
        std::string format)
    : _output_streams(streams),
      _format(std::move(format))
{
    for (auto &severity_streams: _output_streams)
    {
        for (auto &stream: severity_streams.second.first)
        {
            stream.open();
        }
    }
}

client_logger::flag client_logger::char_to_flag(char c) noexcept
{
    switch (c)
    {
        case 'd':
            return flag::DATE;
        case 't':
            return flag::TIME;
        case 's':
            return flag::SEVERITY;
        case 'm':
            return flag::MESSAGE;
        default:
            return flag::NO_FLAG;
    }
}

client_logger::client_logger(const client_logger &other)
    : _output_streams(other._output_streams),
      _format(other._format)
{
    for (auto &severity_streams: _output_streams)
    {
        for (auto &stream: severity_streams.second.first)
        {
            stream.open();
        }
    }
}

client_logger &client_logger::operator=(const client_logger &other)
{
    if (this == &other)
    {
        return *this;
    }

    auto new_streams = other._output_streams;
    for (auto &severity_streams: new_streams)
    {
        for (auto &stream: severity_streams.second.first)
        {
            stream.open();
        }
    }

    _output_streams = std::move(new_streams);
    _format = other._format;

    return *this;
}

client_logger::client_logger(client_logger &&other) noexcept
    : _output_streams(std::move(other._output_streams)),
      _format(std::move(other._format))
{
}

client_logger &client_logger::operator=(client_logger &&other) noexcept
{
    if (this == &other)
    {
        return *this;
    }

    _output_streams = std::move(other._output_streams);
    _format = std::move(other._format);

    return *this;
}

client_logger::~client_logger() noexcept
{
}

client_logger::refcounted_stream::refcounted_stream(const std::string &path)
    : _stream(path, nullptr)
{
}

client_logger::refcounted_stream::refcounted_stream(const client_logger::refcounted_stream &oth)
    : _stream(oth._stream)
{
    if (_stream.second != nullptr)
    {
        auto stream_it = _global_streams.find(_stream.first);
        if (stream_it != _global_streams.end())
        {
            ++(stream_it->second.first);
            _stream.second = &(stream_it->second.second);
        }
    }
}

client_logger::refcounted_stream &
client_logger::refcounted_stream::operator=(const client_logger::refcounted_stream &oth)
{
    if (this == &oth)
    {
        return *this;
    }

    if (_stream.second != nullptr)
    {
        auto current_it = _global_streams.find(_stream.first);
        if (current_it != _global_streams.end())
        {
            if (current_it->second.first > 0)
            {
                --(current_it->second.first);
            }
            if (current_it->second.first == 0)
            {
                current_it->second.second.close();
                _global_streams.erase(current_it);
            }
        }
    }

    _stream = oth._stream;

    if (_stream.second != nullptr)
    {
        auto next_it = _global_streams.find(_stream.first);
        if (next_it != _global_streams.end())
        {
            ++(next_it->second.first);
            _stream.second = &(next_it->second.second);
        }
        else
        {
            _stream.second = nullptr;
        }
    }

    return *this;
}

client_logger::refcounted_stream::refcounted_stream(client_logger::refcounted_stream &&oth) noexcept
    : _stream(std::move(oth._stream))
{
    oth._stream.second = nullptr;
}

client_logger::refcounted_stream &client_logger::refcounted_stream::operator=(client_logger::refcounted_stream &&oth) noexcept
{
    if (this == &oth)
    {
        return *this;
    }

    if (_stream.second != nullptr)
    {
        auto current_it = _global_streams.find(_stream.first);
        if (current_it != _global_streams.end())
        {
            if (current_it->second.first > 0)
            {
                --(current_it->second.first);
            }
            if (current_it->second.first == 0)
            {
                current_it->second.second.close();
                _global_streams.erase(current_it);
            }
        }
    }

    _stream = std::move(oth._stream);
    oth._stream.second = nullptr;

    return *this;
}

void client_logger::refcounted_stream::open()
{
    if (_stream.second != nullptr)
    {
        return;
    }

    auto stream_it = _global_streams.find(_stream.first);
    if (stream_it == _global_streams.end())
    {
        auto inserted = _global_streams.emplace(
            _stream.first,
            std::make_pair(
                static_cast<size_t>(0),
                std::ofstream(_stream.first, std::ios::app)));

        if (!inserted.first->second.second.is_open())
        {
            _global_streams.erase(inserted.first);
            throw std::runtime_error("Failed to open log file stream: " + _stream.first);
        }

        stream_it = inserted.first;
    }

    ++(stream_it->second.first);
    _stream.second = &(stream_it->second.second);
}

client_logger::refcounted_stream::~refcounted_stream()
{
    if (_stream.second == nullptr)
    {
        return;
    }

    auto stream_it = _global_streams.find(_stream.first);
    if (stream_it == _global_streams.end())
    {
        return;
    }

    if (stream_it->second.first > 0)
    {
        --(stream_it->second.first);
    }

    if (stream_it->second.first == 0)
    {
        stream_it->second.second.close();
        _global_streams.erase(stream_it);
    }
}
