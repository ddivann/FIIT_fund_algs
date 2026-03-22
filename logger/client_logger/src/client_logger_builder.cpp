#include <filesystem>
#include <fstream>
#include <array>
#include <vector>
#include <algorithm>
#include <utility>
#include "../include/client_logger_builder.h"

using namespace nlohmann;

namespace
{

const std::array<logger::severity, 6> all_severity_values = {
    logger::severity::trace,
    logger::severity::debug,
    logger::severity::information,
    logger::severity::warning,
    logger::severity::error,
    logger::severity::critical
};

std::vector<std::string> split_path(std::string path)
{
    std::replace(path.begin(), path.end(), '.', '/');

    std::vector<std::string> tokens;
    std::string current;
    for (char ch: path)
    {
        if (ch == '/')
        {
            if (!current.empty())
            {
                tokens.push_back(current);
                current.clear();
            }
            continue;
        }
        current.push_back(ch);
    }

    if (!current.empty())
    {
        tokens.push_back(current);
    }

    return tokens;
}

const json* locate_node(const json &root, const std::string &configuration_path)
{
    if (configuration_path.empty())
    {
        return &root;
    }

    const json *cursor = &root;
    for (const auto &token: split_path(configuration_path))
    {
        if (!cursor->is_object() || !cursor->contains(token))
        {
            return nullptr;
        }
        cursor = &((*cursor)[token]);
    }

    return cursor;
}

}

logger_builder& client_logger_builder::add_file_stream(
    std::string const &stream_file_path,
    logger::severity severity) &
{
    if (stream_file_path.empty())
    {
        return *this;
    }

    _output_streams[severity].first.emplace_front(stream_file_path);
    return *this;
}

logger_builder& client_logger_builder::add_console_stream(
    logger::severity severity) &
{
    _output_streams[severity].second = true;
    return *this;
}

logger_builder& client_logger_builder::transform_with_configuration(
    std::string const &configuration_file_path,
    std::string const &configuration_path) &
{
    if (configuration_file_path.empty() || !std::filesystem::exists(configuration_file_path))
    {
        return *this;
    }

    std::ifstream configuration_stream(configuration_file_path);
    if (!configuration_stream.is_open())
    {
        return *this;
    }

    json root;
    try
    {
        configuration_stream >> root;
    }
    catch (...)
    {
        return *this;
    }

    const json *config_node = locate_node(root, configuration_path);
    if (config_node == nullptr || !config_node->is_object())
    {
        return *this;
    }

    if (config_node->contains("format") && (*config_node)["format"].is_string())
    {
        set_format((*config_node)["format"].get<std::string>());
    }

    if (config_node->contains("destinations") && (*config_node)["destinations"].is_array())
    {
        for (const auto &destination: (*config_node)["destinations"])
        {
            if (!destination.is_object() || !destination.contains("severity") || !destination["severity"].is_array())
            {
                continue;
            }

            const bool is_console = destination.contains("type") && destination["type"].is_string() &&
                destination["type"].get<std::string>() == "console";
            const bool is_file = destination.contains("type") && destination["type"].is_string() &&
                destination["type"].get<std::string>() == "file";

            std::string file_path;
            if (is_file && destination.contains("path") && destination["path"].is_string())
            {
                file_path = destination["path"].get<std::string>();
            }

            for (const auto &severity_node: destination["severity"])
            {
                if (!severity_node.is_string())
                {
                    continue;
                }

                try
                {
                    logger::severity sev = string_to_severity(severity_node.get<std::string>());
                    if (is_console)
                    {
                        add_console_stream(sev);
                    }
                    if (is_file && !file_path.empty())
                    {
                        add_file_stream(file_path, sev);
                    }
                }
                catch (...)
                {
                    continue;
                }
            }
        }
    }

    json mutable_node = *config_node;
    for (const auto sev: all_severity_values)
    {
        parse_severity(sev, mutable_node);
    }

    return *this;
}

logger_builder& client_logger_builder::clear() &
{
    _output_streams.clear();
    _format = "%m";
    return *this;
}

logger *client_logger_builder::build() const
{
    return new client_logger(_output_streams, _format);
}

logger_builder& client_logger_builder::set_format(const std::string &format) &
{
    _format = format;
    return *this;
}

void client_logger_builder::parse_severity(logger::severity sev, nlohmann::json& j)
{
    const std::string severity_key = logger::severity_to_string(sev);
    if (!j.contains(severity_key))
    {
        return;
    }

    const auto &severity_cfg = j[severity_key];
    if (severity_cfg.is_object())
    {
        if (severity_cfg.contains("console") && severity_cfg["console"].is_boolean() && severity_cfg["console"].get<bool>())
        {
            add_console_stream(sev);
        }

        if (severity_cfg.contains("file") && severity_cfg["file"].is_string())
        {
            add_file_stream(severity_cfg["file"].get<std::string>(), sev);
        }

        if (severity_cfg.contains("files") && severity_cfg["files"].is_array())
        {
            for (const auto &file_node: severity_cfg["files"])
            {
                if (file_node.is_string())
                {
                    add_file_stream(file_node.get<std::string>(), sev);
                }
            }
        }
    }
}

logger_builder& client_logger_builder::set_destination(const std::string &format) &
{
    if (format.empty())
    {
        return *this;
    }

    for (const auto sev: all_severity_values)
    {
        add_file_stream(format, sev);
    }

    return *this;
}
