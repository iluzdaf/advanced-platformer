#include "playtest_options.hpp"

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
            "the arguments are --seed <run seed> --levels <levels> [--assets <directory>] "
            "[--bot <directory>] [--level <first level>] [--seconds <seconds per level>] "
            "[--record <file>]";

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

    PlaytestOptions parsePlaytestOptions(std::span<char* const> arguments)
    {
        PlaytestOptions options;
        std::optional<std::uint32_t> runSeed;
        std::optional<int> levels;
        options.secondsPerLevel = DefaultPlaytestSecondsPerLevel;
        for (std::size_t index = 1; index < arguments.size(); ++index)
        {
            const std::string_view option = arguments[index];
            if (option == "--seed")
            {
                runSeed =
                    parsedNumber<std::uint32_t>(optionValue(arguments, index, option), option);
            }
            else if (option == "--levels")
            {
                levels = parsedNumber<int>(optionValue(arguments, index, option), option);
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
                options.firstLevel =
                    parsedNumber<int>(optionValue(arguments, index, option), option);
            }
            else if (option == "--seconds")
            {
                options.secondsPerLevel =
                    parsedNumber<float>(optionValue(arguments, index, option), option);
            }
            else
            {
                throw std::invalid_argument(std::string(Usage));
            }
        }
        if (!runSeed.has_value() || !levels.has_value())
        {
            throw std::invalid_argument(std::string(Usage));
        }
        if (*levels < 1)
        {
            throw std::invalid_argument("--levels must be 1 or more");
        }
        if (options.firstLevel < 1)
        {
            throw std::invalid_argument("--level must be 1 or more");
        }
        if (!(options.secondsPerLevel > 0.0F))
        {
            throw std::invalid_argument("--seconds must be positive");
        }
        options.runSeed = *runSeed;
        options.levels = *levels;
        return options;
    }
}
