#include "launch_options.hpp"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#include "playtest.hpp"

namespace advanced_platformer
{
    namespace
    {
        constexpr std::string_view Usage =
            "the arguments are [--seed <run seed>] [--assets <directory>] [--bot <directory>] "
            "[--level <level>] [--levels <levels>] [--seconds <seconds per level>] [--record "
            "<file>]";

        template <class T> T parsedNumber(std::string_view text, std::string_view option)
        {
            T value{};
            const auto [end, error] =
                std::from_chars(text.data(), text.data() + text.size(), value);
            if (error != std::errc{} || end != text.data() + text.size())
            {
                throw std::invalid_argument(std::string(option) + " needs a number");
            }
            return value;
        }

        std::string_view optionValue(
            std::span<char* const> arguments,
            std::size_t& index,
            std::string_view option)
        {
            if (index + 1 == arguments.size())
            {
                throw std::invalid_argument(std::string(option) + " needs a value");
            }
            return arguments[++index];
        }
    }

    LaunchOptions parseLaunchOptions(std::span<char* const> arguments)
    {
        LaunchOptions options;
        std::optional<float> seconds;
        for (std::size_t index = 1; index < arguments.size(); ++index)
        {
            const std::string_view option = arguments[index];
            if (option == "--seed")
            {
                options.runSeed =
                    parsedNumber<std::uint32_t>(optionValue(arguments, index, option), option);
            }
            else if (option == "--assets")
            {
                options.assetDirectory = optionValue(arguments, index, option);
            }
            else if (option == "--bot")
            {
                options.botDirectory = optionValue(arguments, index, option);
            }
            else if (option == "--record")
            {
                options.recordFile = optionValue(arguments, index, option);
            }
            else if (option == "--level")
            {
                options.level = parsedNumber<int>(optionValue(arguments, index, option), option);
            }
            else if (option == "--levels")
            {
                options.levels = parsedNumber<int>(optionValue(arguments, index, option), option);
            }
            else if (option == "--seconds")
            {
                seconds = parsedNumber<float>(optionValue(arguments, index, option), option);
            }
            else
            {
                throw std::invalid_argument(std::string(Usage));
            }
        }
        if (options.level.has_value() && *options.level < 1)
        {
            throw std::invalid_argument("--level must be 1 or more");
        }
        if (options.levels.has_value() && !options.botDirectory.has_value())
        {
            throw std::invalid_argument("--levels needs --bot");
        }
        if (options.levels.has_value() && *options.levels < options.level.value_or(1))
        {
            throw std::invalid_argument("--levels must reach the level to watch");
        }
        if (seconds.has_value() && !(*seconds > 0.0F))
        {
            throw std::invalid_argument("--seconds must be positive");
        }
        if (seconds.has_value() && !(options.level.has_value() && options.botDirectory.has_value()))
        {
            throw std::invalid_argument("--seconds needs --bot and --level");
        }
        options.secondsPerLevel = seconds.value_or(DefaultPlaytestSecondsPerLevel);
        return options;
    }
}
