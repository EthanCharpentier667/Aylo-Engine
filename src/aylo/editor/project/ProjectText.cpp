/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ProjectText
*/

#include "ProjectText.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <iterator>
#include <locale>
#include <optional>
#include <ranges>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "editor/project/LuauTokens.hpp"

namespace aylo::editor::project {
namespace {
constexpr std::string_view kPluginsSetting = "plugins";
/// The sections of a client, set together: a new one goes with the others.
constexpr std::array<std::string_view, 7> kClientSections{"platform", "renderer", "window",  "audio",
                                                          "vulkan",   "raylib",   "graphics"};

/// @brief A text and its tokens. The indices below are those of its tokens; past the last one, there is an empty one.
class Source {
  public:
    explicit Source(std::string_view text) : _text{text}, _tokens{readTokens(text)} {}

    [[nodiscard]] std::size_t size() const noexcept { return _tokens.size(); }
    [[nodiscard]] Token at(std::size_t index) const {
        return index < _tokens.size() ? _tokens.at(index) : Token{.start = _text.size(), .end = _text.size()};
    }
    [[nodiscard]] std::string_view text(std::size_t index) const {
        const Token token = at(index);
        return _text.substr(token.start, token.end - token.start);
    }
    /// @return The text of the tokens from @p first to @p last, not included.
    [[nodiscard]] std::string_view text(std::size_t first, std::size_t last) const {
        return first < last ? _text.substr(at(first).start, at(last - 1).end - at(first).start) : std::string_view{};
    }
    /// @return Whether the token @p index is the mark or the keyword @p mark.
    [[nodiscard]] bool is(std::size_t index, std::string_view mark) const {
        const TokenKind kind = at(index).kind;
        return (kind == TokenKind::kSymbol || kind == TokenKind::kName) && text(index) == mark;
    }
    [[nodiscard]] std::string_view whole() const noexcept { return _text; }

  private:
    std::string_view _text;
    std::vector<Token> _tokens;
};

/// @brief Some tokens in a row.
struct Range {
    std::size_t first{0};  ///< The first one.
    std::size_t last{0};   ///< Past the last one.
};

/// @return Past the bracket that closes the one at @p open.
std::size_t closeOf(const Source& source, std::size_t open) {
    int depth = 0;
    for (std::size_t index = open; index < source.size(); ++index) {
        if (source.is(index, "(") || source.is(index, "{") || source.is(index, "[")) {
            ++depth;
        } else if (source.is(index, ")") || source.is(index, "}") || source.is(index, "]")) {
            if (--depth == 0) {
                return index + 1;
            }
        }
    }
    return source.size();
}

/// @return Past what follows the name or the parentheses before @p index: fields, indices, calls.
std::size_t suffixesEnd(const Source& source, std::size_t index) {
    while (index < source.size()) {
        if ((source.is(index, ".") || source.is(index, ":")) && source.at(index + 1).kind == TokenKind::kName) {
            index += 2;
        } else if (source.is(index, "(") || source.is(index, "[") || source.is(index, "{")) {
            index = closeOf(source, index);
        } else if (source.at(index).kind == TokenKind::kString) {
            ++index;  // f"text"
        } else {
            break;
        }
    }
    return index;
}

/// @return Whether the token @p index is an operator between two values.
bool isBinary(const Source& source, std::size_t index) {
    constexpr std::array<std::string_view, 16> kOperators{"+",  "-",  "*", "/", "//", "%",  "^",   "..",
                                                          "==", "~=", "<", ">", "<=", ">=", "and", "or"};
    return std::ranges::any_of(kOperators, [&](std::string_view mark) { return source.is(index, mark); });
}

/// @return Past the value that starts at @p index; nothing for what is not read here (a function, an `if`).
std::optional<std::size_t> operandEnd(const Source& source, std::size_t index) {
    while (source.is(index, "not") || source.is(index, "-") || source.is(index, "#")) {
        ++index;
    }
    if (source.is(index, "function") || source.is(index, "if") || index >= source.size()) {
        return std::nullopt;
    }
    switch (source.at(index).kind) {
        case TokenKind::kNumber:
        case TokenKind::kString:
        case TokenKind::kInterpolated:
            return index + 1;
        case TokenKind::kName:
            return suffixesEnd(source, index + 1);
        case TokenKind::kSymbol:
            break;
    }
    if (source.is(index, "{")) {
        return closeOf(source, index);
    }
    return source.is(index, "(") ? std::optional{suffixesEnd(source, closeOf(source, index))} : std::nullopt;
}

/// @return Past the expression that starts at @p first; nothing for one that is not read here.
std::optional<std::size_t> expressionEnd(const Source& source, std::size_t first) {
    std::optional<std::size_t> end = operandEnd(source, first);
    while (end && isBinary(source, *end)) {
        end = operandEnd(source, *end + 1);
    }
    return end;
}

/// @return The items of the list @p table, which starts with its `{`; an item may be `name = value`.
std::vector<Range> itemsOf(const Source& source, Range table) {
    std::vector<Range> items;
    std::size_t first = table.first + 1;
    std::size_t index = first;
    while (index + 1 < table.last) {
        if (source.is(index, ",") || source.is(index, ";")) {
            items.push_back({.first = first, .last = index});
            first = ++index;
        } else if (source.is(index, "{") || source.is(index, "(") || source.is(index, "[")) {
            index = closeOf(source, index);
        } else {
            ++index;
        }
    }
    if (first < index) {
        items.push_back({.first = first, .last = index});
    }
    return items;
}

/// @return Whether @p range is a value written as it is: a string, a number, a boolean, or a list of them.
// NOLINTNEXTLINE(misc-no-recursion): the depth is the depth of the tables the user wrote.
bool isLiteral(const Source& source, Range range) {
    std::size_t first = range.first;
    if (source.is(first, "{")) {
        return closeOf(source, first) == range.last &&
               // NOLINTNEXTLINE(misc-no-recursion): the same.
               std::ranges::all_of(itemsOf(source, range), [&](Range item) { return isLiteral(source, item); });
    }
    if (source.is(first, "-") && source.at(first + 1).kind == TokenKind::kNumber) {
        ++first;
    }
    const TokenKind kind = source.at(first).kind;
    return first + 1 == range.last && (kind == TokenKind::kNumber || kind == TokenKind::kString ||
                                       source.is(first, "true") || source.is(first, "false"));
}

/// @brief A place that gives a setting its value.
struct Assignment {
    std::string setting;       ///< The setting: `window.title`.
    std::size_t statement{0};  ///< The first token of the statement it is in.
    Range value;               ///< Its value.
    bool read{true};           ///< Whether the end of the value could be found.
};

/// @brief Adds the settings of @p table, the value of @p owner, to @p found: `window = { title = "Game" }`.
// NOLINTNEXTLINE(misc-no-recursion): the depth is the depth of the tables the user wrote.
void addFields(const Source& source, const Assignment& owner, std::vector<Assignment>& found) {
    for (const Range item : itemsOf(source, owner.value)) {
        if (source.at(item.first).kind != TokenKind::kName || !source.is(item.first + 1, "=")) {
            continue;
        }
        const Assignment field{.setting = std::format("{}.{}", owner.setting, source.text(item.first)),
                               .statement = owner.statement,
                               .value = {.first = item.first + 2, .last = item.last}};
        found.push_back(field);
        if (source.is(field.value.first, "{") && closeOf(source, field.value.first) == field.value.last) {
            addFields(source, field, found);
        }
    }
}

/// @return Each place of @p source that gives a setting its value, in order: `engine.settings.<setting> = <value>`.
std::vector<Assignment> readAssignments(const Source& source) {
    std::vector<Assignment> found;
    for (std::size_t index = 0; index < source.size(); ++index) {
        if (!source.is(index, "engine") || !source.is(index + 1, ".") || !source.is(index + 2, "settings") ||
            (index > 0 && source.is(index - 1, "."))) {
            continue;
        }
        Assignment assignment{.statement = index};
        std::size_t at = index + 3;
        while (source.is(at, ".") && source.at(at + 1).kind == TokenKind::kName) {
            assignment.setting += std::format("{}{}", assignment.setting.empty() ? "" : ".", source.text(at + 1));
            at += 2;
        }
        if (assignment.setting.empty() || !source.is(at, "=")) {
            continue;  // read, not given
        }
        const std::optional<std::size_t> end = expressionEnd(source, at + 1);
        assignment.read = end.has_value();
        assignment.value = {.first = at + 1, .last = end.value_or(at + 2)};
        found.push_back(assignment);
        if (end && source.is(at + 1, "{") && closeOf(source, at + 1) == *end) {
            addFields(source, assignment, found);
        }
        index = at;
    }
    return found;
}

/// @return The part of @p assignment that holds its value as it is, after an `or` if there is one; nothing if it is
/// computed.
std::optional<Range> literalOf(const Source& source, const Assignment& assignment) {
    if (!assignment.read) {
        return std::nullopt;
    }
    if (isLiteral(source, assignment.value)) {
        return assignment.value;
    }
    std::optional<std::size_t> last;
    for (std::size_t index = assignment.value.first; index < assignment.value.last;) {
        if (source.is(index, "or")) {
            last = index + 1;
        } else if (source.is(index, "and")) {
            return std::nullopt;  // a choice between two values: `isServer and 1 or 2`
        }
        const bool opens = source.is(index, "(") || source.is(index, "{") || source.is(index, "[");
        index = opens ? closeOf(source, index) : index + 1;
    }
    const Range fallback{.first = last.value_or(0), .last = assignment.value.last};
    return last && isLiteral(source, fallback) ? std::optional{fallback} : std::nullopt;
}

/// @return The places that give @p setting its value.
std::vector<Assignment> placesOf(const Source& source, std::string_view setting) {
    std::vector<Assignment> places = readAssignments(source);
    std::erase_if(places, [&](const Assignment& place) { return place.setting != setting; });
    return places;
}

/// @return Where the line that holds @p position starts.
std::size_t lineStart(std::string_view text, std::size_t position) {
    const std::size_t before = position == 0 ? std::string_view::npos : text.rfind('\n', position - 1);
    return before == std::string_view::npos ? 0 : before + 1;
}

/// @return Where the line that holds @p position ends, its line break not included.
std::size_t lineEnd(std::string_view text, std::size_t position) {
    std::size_t end = std::min(text.find('\n', position), text.size());
    if (end > position && text.at(end - 1) == '\r') {
        --end;
    }
    return end;
}

/// @return The blanks the line that holds @p position starts with.
std::string_view indentOf(std::string_view text, std::size_t position) {
    const std::size_t start = lineStart(text, position);
    const std::size_t end = std::min(text.find_first_not_of(" \t", start), text.size());
    return text.substr(start, end - start);
}

/// @return How the lines of @p text end.
std::string_view lineBreakOf(std::string_view text) { return text.contains("\r\n") ? "\r\n" : "\n"; }

/// @return Whether @p section is set by a client, with its window.
bool isClientSection(std::string_view section) {
    const std::span<const std::string_view> sections{kClientSections};
    return std::ranges::find(sections, section) != sections.end();
}

/// @return The section @p setting is in: `window` for `window.title`.
std::string_view sectionOf(std::string_view setting) { return setting.substr(0, setting.find('.')); }

/// @return @p text with @p line after the last setting of the section of @p setting; of a client's, for a client's;
/// else at the end.
std::string withLine(const std::string& text, std::string_view setting, std::string_view line) {
    const Source source{text};
    const std::vector<Assignment> places = readAssignments(source);
    const auto last = [&](auto belongs) {
        const auto found = std::ranges::find_if(std::views::reverse(places), [&](const Assignment& place) {
            return place.read && belongs(sectionOf(place.setting));
        });
        return found == std::ranges::rend(places) ? std::optional<Assignment>{} : std::optional{*found};
    };
    const std::string_view section = sectionOf(setting);
    std::optional<Assignment> after = last([&](std::string_view other) { return other == section; });
    if (!after && isClientSection(section)) {
        after = last(isClientSection);
    }
    const std::string_view lineBreak = lineBreakOf(text);
    std::string changed = text;
    if (!after) {
        if (!changed.empty() && !changed.ends_with('\n')) {
            changed += lineBreak;
        }
        return std::format("{}{}{}{}", changed, changed.empty() ? "" : lineBreak, line, lineBreak);
    }
    // After the whole statement: a field may be in the middle of a table.
    const std::size_t statement = source.at(after->statement).start;
    std::size_t end = after->value.last;
    for (const Assignment& place : places) {
        if (place.statement == after->statement) {
            end = std::max(end, place.value.last);
        }
    }
    changed.insert(lineEnd(text, source.at(end - 1).end),
                   std::format("{}{}{}", lineBreak, indentOf(text, statement), line));
    return changed;
}

/// @return @p text with @p name at the end of the list @p list of @p source.
std::string withItem(const Source& source, Range list, const std::string& name) {
    std::string text{source.whole()};
    const std::vector<Range> items = itemsOf(source, list);
    if (items.empty()) {
        const std::size_t open = source.at(list.first).start;
        const std::size_t close = source.at(list.last - 1).end;
        // What an empty list may hold is a comment, which stays.
        const std::string_view inside = source.whole().substr(open + 1, close - open - 2);
        if (inside.contains("--")) {
            text.insert(open + 1, std::format(" {},", name));
        } else {
            text.replace(open, close - open, std::format("{{ {} }}", name));
        }
        return text;
    }
    const Range last = items.back();
    const std::size_t lastEnd = source.at(last.last - 1).end;
    const bool hasComma = source.is(last.last, ",") || source.is(last.last, ";");
    const std::size_t end = hasComma ? source.at(last.last).end : lastEnd;
    const std::size_t close = source.at(list.last - 1).start;
    const bool isClosedBelow = lineEnd(text, end) < close;
    const bool isAloneOnLine =
        text.find_first_not_of(" \t", lineStart(text, source.at(last.first).start)) == source.at(last.first).start;
    if (isClosedBelow && isAloneOnLine) {
        const std::string line = std::format("{}{}{},", lineBreakOf(text), indentOf(text, end), name);
        text.insert(lineEnd(text, end), line);  // after a comment, if there is one
        if (!hasComma) {
            text.insert(lastEnd, ",");
        }
        return text;
    }
    text.insert(end, std::format("{} {}{}", hasComma ? "" : ",", name, hasComma ? "," : ""));
    return text;
}

/// @return @p source without the item @p item of the list @p list: its line goes with it when it is alone there.
std::string withoutItem(const Source& source, Range list, Range item) {
    std::string text{source.whole()};
    std::size_t start = source.at(item.first).start;
    std::size_t end = source.at(item.last - 1).end;
    const bool hasComma = source.is(item.last, ",") || source.is(item.last, ";");
    if (hasComma) {
        end = source.at(item.last).end;
    }
    const std::size_t next = source.at(hasComma ? item.last + 1 : item.last).start;
    const std::size_t line = lineStart(text, start);
    const std::size_t lineLast = lineEnd(text, end);
    const bool isAlone = text.find_first_not_of(" \t", line) == start && next > lineLast;
    if (isAlone && line > 0) {
        const std::size_t past = std::min(text.find('\n', lineLast), text.size() - 1) + 1;
        return text.erase(line, past - line);
    }
    if (!hasComma && item.first > list.first + 1) {
        start = source.at(item.first - 1).start;  // the comma before the last one
    } else if (next <= lineLast) {
        end = next;
    }
    if (!hasComma && item.first == list.first + 1) {
        start = source.at(list.first).end;  // it was the only one: `{}`
        end = source.at(list.last - 1).start;
    }
    return text.erase(start, end - start);
}

/// @return The lists of plugins of @p source.
std::vector<Range> pluginLists(const Source& source) {
    std::vector<Range> lists;
    for (const Assignment& place : placesOf(source, kPluginsSetting)) {
        if (place.read && source.is(place.value.first, "{") && closeOf(source, place.value.first) == place.value.last) {
            lists.push_back(place.value);
        }
    }
    return lists;
}

/// @return The item of @p list that names @p plugin; nothing if none does.
std::optional<Range> itemNamed(const Source& source, Range list, std::string_view plugin) {
    for (const Range item : itemsOf(source, list)) {
        if (item.last == item.first + 1 && readString(source.text(item.first)) == plugin) {
            return item;
        }
    }
    return std::nullopt;
}
}  // namespace

ProjectText::ProjectText(std::string text) : _text{std::move(text)} {}

const std::string& ProjectText::getText() const noexcept { return _text; }

ValueText ProjectText::find(std::string_view setting) const {
    const Source source{_text};
    ValueText value;
    for (const Assignment& place : placesOf(source, setting)) {
        const std::optional<Range> literal = literalOf(source, place);
        if (!literal) {
            const std::string_view whole = source.whole();
            const std::size_t start = source.at(place.value.first).start;
            return {.source = ValueSource::kComputed,
                    .text = std::string{place.read ? source.text(place.value.first, place.value.last)
                                                   : whole.substr(start, lineEnd(whole, start) - start)}};
        }
        const std::string_view text = source.text(literal->first, literal->last);
        if (value.source != ValueSource::kAbsent && value.text != text) {
            return {.source = ValueSource::kSeveral, .text = value.text};
        }
        value.text = text;
        value.source = literal->first == place.value.first ? ValueSource::kWritten : ValueSource::kFallback;
    }
    return value;
}

bool ProjectText::set(std::string_view setting, std::string_view literal) {
    if (!find(setting).isEditable()) {
        return false;
    }
    const std::string before = _text;
    const Source source{before};
    const std::vector<Assignment> places = placesOf(source, setting);
    if (places.empty()) {
        _text = withLine(before, setting, std::format("engine.settings.{} = {}", setting, literal));
        return true;
    }
    for (const Assignment& place : std::views::reverse(places)) {  // the last one first: the others do not move
        if (const std::optional<Range> range = literalOf(source, place)) {
            const std::size_t start = source.at(range->first).start;
            _text.replace(start, source.at(range->last - 1).end - start, literal);
        }
    }
    return true;
}

std::size_t ProjectText::getPluginListCount() const { return pluginLists(Source{_text}).size(); }

std::vector<std::string> ProjectText::getPlugins() const {
    const Source source{_text};
    std::vector<std::string> plugins;
    for (const Range list : pluginLists(source)) {
        for (const Range item : itemsOf(source, list)) {
            std::optional<std::string> name =
                item.last == item.first + 1 ? readString(source.text(item.first)) : std::nullopt;
            if (name && std::ranges::find(plugins, *name) == plugins.end()) {
                plugins.push_back(*std::move(name));
            }
        }
    }
    return plugins;
}

PluginListed ProjectText::isListed(std::string_view plugin) const {
    const Source source{_text};
    const std::vector<Range> lists = pluginLists(source);
    const auto naming =
        std::ranges::count_if(lists, [&](Range list) { return itemNamed(source, list, plugin).has_value(); });
    if (naming == 0) {
        return PluginListed::kNo;
    }
    return naming == std::ssize(lists) ? PluginListed::kAll : PluginListed::kSome;
}

bool ProjectText::addPlugin(std::string_view plugin) {
    const std::string name = toLiteral(plugin);
    const std::size_t count = getPluginListCount();
    if (count == 0) {
        if (!placesOf(Source{_text}, kPluginsSetting).empty()) {
            return false;  // computed
        }
        _text = withLine(_text, kPluginsSetting, std::format("engine.settings.{} = {{ {} }}", kPluginsSetting, name));
        return true;
    }
    for (std::size_t index = 0; index < count; ++index) {
        const std::string before = _text;
        const Source source{before};
        const Range list = pluginLists(source).at(index);
        if (!itemNamed(source, list, plugin)) {
            _text = withItem(source, list, name);
        }
    }
    return placesOf(Source{_text}, kPluginsSetting).size() == count;
}

void ProjectText::removePlugin(std::string_view plugin) {
    const std::size_t count = getPluginListCount();
    for (std::size_t index = 0; index < count; ++index) {
        const std::string before = _text;
        const Source source{before};
        const Range list = pluginLists(source).at(index);
        if (const std::optional<Range> item = itemNamed(source, list, plugin)) {
            _text = withoutItem(source, list, *item);
        }
    }
}

std::string toLiteral(std::string_view text) {
    constexpr unsigned char kSpace = 0x20;
    constexpr unsigned char kDelete = 0x7F;
    std::string literal{'"'};
    for (const char character : text) {
        const auto byte = static_cast<unsigned char>(character);
        if (character == '"' || character == '\\') {
            literal += '\\';
            literal += character;
        } else if (byte < kSpace || byte == kDelete) {
            literal += std::format("\\{:03d}", byte);
        } else {
            literal += character;  // UTF-8 as it is
        }
    }
    return literal + '"';
}

std::optional<std::string> readString(std::string_view literal) {
    if (literal.size() < 2 || (literal.front() != '"' && literal.front() != '\'') ||
        literal.back() != literal.front()) {
        return std::nullopt;
    }
    constexpr std::string_view kEscapes = "abfnrtv";
    constexpr std::string_view kEscaped = "\a\b\f\n\r\t\v";
    constexpr std::size_t kMostDigits = 3;
    std::string text;
    const std::string_view inside = literal.substr(1, literal.size() - 2);
    for (std::size_t at = 0; at < inside.size(); ++at) {
        if (inside.at(at) != '\\' || at + 1 >= inside.size()) {
            text += inside.at(at);
            continue;
        }
        ++at;
        const std::string_view rest = inside.substr(at);
        const std::size_t digits = std::min({rest.find_first_not_of("0123456789"), rest.size(), kMostDigits});
        if (digits > 0) {
            unsigned int byte = 0;
            for (const char digit : rest.substr(0, digits)) {
                byte = (byte * 10) + static_cast<unsigned int>(digit - '0');
            }
            text += static_cast<char>(byte);
            at += digits - 1;
        } else if (const std::size_t known = kEscapes.find(rest.front()); known != std::string_view::npos) {
            text += kEscaped.at(known);
        } else {
            text += rest.front();
        }
    }
    return text;
}

std::optional<double> readNumber(std::string_view literal) {
    std::string digits;
    std::ranges::copy_if(literal, std::back_inserter(digits),
                         [](char character) { return character != '_' && character != ' '; });
    // Not std::from_chars(): not every standard library reads a double with it.
    std::istringstream stream{digits};
    stream.imbue(std::locale::classic());
    double number = 0.0;
    return stream >> number && stream.peek() == std::istringstream::traits_type::eof() ? std::optional{number}
                                                                                       : std::nullopt;
}

std::optional<std::vector<double>> readNumbers(std::string_view literal) {
    const Source source{literal};
    if (!source.is(0, "{") || closeOf(source, 0) != source.size()) {
        return std::nullopt;
    }
    std::vector<double> numbers;
    for (const Range item : itemsOf(source, {.first = 0, .last = source.size()})) {
        const std::optional<double> number = readNumber(source.text(item.first, item.last));
        if (!number) {
            return std::nullopt;
        }
        numbers.push_back(*number);
    }
    return numbers;
}

std::string toLiteral(double number) { return std::format("{}", number); }

}  // namespace aylo::editor::project
