#include "catch_amalgamated.hpp"

#include "serialization/binary.h"
#include "serialization/json.h"

#include <limits>
#include <string>
#include <vector>

TEST_CASE("JSON values have independent copy semantics and round trip", "[serialization][json]") {
    neon::json::Value original(neon::json::Type::Object);
    original["name"] = neon::json::Value("quoted \"name\"\n");
    original["number"] = neon::json::Value(1.25);
    original["items"].push_back(neon::json::Value(1));
    original["items"].push_back(neon::json::Value(true));

    const std::string encoded = neon::json::stringify(original, 2);
    std::string error;
    const auto decoded = neon::json::parse(encoded, &error);
    REQUIRE(error.empty());
    REQUIRE(decoded == original);

    neon::json::Value copy = original;
    copy["number"] = neon::json::Value(9.0);
    REQUIRE(original["number"].as_number() == 1.25);
    REQUIRE(copy["number"].as_number() == 9.0);

    const auto unicode = neon::json::parse("\"\\uD83D\\uDE00\"");
    REQUIRE(unicode.is_string());
    REQUIRE(unicode.as_string().size() == 4);
}

TEST_CASE("JSON rejects malformed input without requiring an error pointer", "[serialization][json]") {
    const std::vector<std::string> invalid = {
        "", "{", "[1,]", "01", "1e", "1+2", "true false", "\"\\uD800\""
    };
    for (const auto& text : invalid) {
        std::string error;
        const auto value = neon::json::parse(text, &error);
        REQUIRE(value.is_null());
        REQUIRE_FALSE(error.empty());
    }
    REQUIRE(neon::json::parse("").is_null());

    neon::json::Value non_finite = neon::json::Value(
        std::numeric_limits<double>::infinity());
    REQUIRE_THROWS_AS(neon::json::stringify(non_finite), std::invalid_argument);
}

TEST_CASE("binary writer and reader round trip little-endian values", "[serialization][binary]") {
    neon::binary::ByteWriter writer;
    writer.write_u8(0xAB);
    writer.write_u16(0x1234);
    writer.write_u32(0x89ABCDEFu);
    writer.write_i32(-42);
    writer.write_f32(1.5f);
    writer.write_string(std::string("a\0b", 3));
    writer.write_vec3(neon::math::Vec3(1.0f, 2.0f, 3.0f));

    neon::binary::ByteReader reader(writer.data());
    REQUIRE(reader.read_u8() == 0xAB);
    REQUIRE(reader.read_u16() == 0x1234);
    REQUIRE(reader.read_u32() == 0x89ABCDEFu);
    REQUIRE(reader.read_i32() == -42);
    REQUIRE(reader.read_f32() == 1.5f);
    REQUIRE(reader.read_string() == std::string("a\0b", 3));
    REQUIRE(reader.read_f32() == 1.0f);
    REQUIRE(reader.read_f32() == 2.0f);
    REQUIRE(reader.read_f32() == 3.0f);
    REQUIRE(reader.ok());
    REQUIRE(reader.available() == 0);
}

TEST_CASE("binary headers validate and truncated reads stay in bounds", "[serialization][binary]") {
    neon::binary::ByteWriter writer;
    neon::binary::write_header(writer, 123);
    neon::binary::ByteReader reader(writer.data());
    neon::u32 payload_size = 0;
    REQUIRE(neon::binary::read_header(reader, payload_size));
    REQUIRE(payload_size == 123);

    auto bad_data = writer.data();
    bad_data[0] = 'X';
    neon::binary::ByteReader bad_reader(bad_data);
    REQUIRE_FALSE(neon::binary::read_header(bad_reader, payload_size));

    const std::vector<neon::u8> truncated = {1, 2, 3};
    neon::binary::ByteReader truncated_reader(truncated);
    REQUIRE(truncated_reader.read_u32() == 0);
    REQUIRE_FALSE(truncated_reader.ok());
    REQUIRE(truncated_reader.available() == 0);
}
