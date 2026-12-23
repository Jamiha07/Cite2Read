// test_json_writer.cpp
// Tests for JsonWriter, and for the JSON checker we use to test it.

#include <cstddef>
#include <string>

#include "json_check.h"
#include "json_writer.h"
#include "test_support.h"

namespace {

void testCheckerItself() {
    // If the checker were wrong, the other tests would prove nothing, so test it first.
    CHECK(isValidJson("{}"));
    CHECK(isValidJson("[]"));
    CHECK(isValidJson(" {\"a\": [1, 2.5, -3e2, true, false, null, \"x\"]} "));
    CHECK(isValidJson("\"a\\n\\\"b\\u00e9\""));
    CHECK(!isValidJson(""));
    CHECK(!isValidJson("{"));
    CHECK(!isValidJson("{\"a\":1,}"));          // trailing comma
    CHECK(!isValidJson("[1 2]"));               // missing comma
    CHECK(!isValidJson("{\"a\" 1}"));           // missing colon
    CHECK(!isValidJson("{a:1}"));               // key without quotes
    CHECK(!isValidJson("\"line\nbreak\""));     // raw line break inside a string
    CHECK(!isValidJson("\"bad \\q escape\""));
    CHECK(!isValidJson("{} {}"));               // two values
    CHECK(!isValidJson("01x"));
}

void testSimpleObject() {
    JsonWriter json;
    json.beginObject();
    json.key("name").value("Ana");
    json.key("age").value(31);
    json.key("ok").value(true);
    json.key("ratio").value(0.5);
    json.endObject();
    CHECK(json.str() == "{\"name\":\"Ana\",\"age\":31,\"ok\":true,\"ratio\":0.5000}");
    CHECK(isValidJson(json.str()));
}

void testArraysAndNesting() {
    JsonWriter json;
    json.beginObject();
    json.key("years").beginArray().value(2019).value(2020).value(2021).endArray();
    json.key("empty").beginArray().endArray();
    json.key("people").beginArray();
    json.beginObject().key("n").value("a").endObject();
    json.beginObject().key("n").value("b").endObject();
    json.endArray();
    json.key("after").value("x");
    json.endObject();
    CHECK(json.str() ==
          "{\"years\":[2019,2020,2021],\"empty\":[],\"people\":[{\"n\":\"a\"},{\"n\":\"b\"}],\"after\":\"x\"}");
    CHECK(isValidJson(json.str()));
}

void testTopLevelArrayAndEmptyObject() {
    JsonWriter list;
    list.beginArray().value("a").value("b").endArray();
    CHECK(list.str() == "[\"a\",\"b\"]");

    JsonWriter empty;
    empty.beginObject().endObject();
    CHECK(empty.str() == "{}");
}

void testNumberTypes() {
    JsonWriter json;
    json.beginArray();
    json.value(static_cast<std::size_t>(18446744073709551615ULL));
    json.value(static_cast<long long>(-5));
    json.value(0);
    json.endArray();
    CHECK(json.str() == "[18446744073709551615,-5,0]");
    CHECK(isValidJson(json.str()));
}

void testEscaping() {
    JsonWriter json;
    json.beginObject();
    json.key("tricky").value("He said \"hi\" \\ back\nnew line\ttab\r");
    json.key("control").value(std::string("a\x01" "b\x1f" "c"));
    json.key("quote\"in key").value(1);
    json.endObject();
    CHECK(isValidJson(json.str()));
    CHECK(json.str().find("\\\"hi\\\"") != std::string::npos);
    CHECK(json.str().find("\\n") != std::string::npos);
    CHECK(json.str().find("\\u0001") != std::string::npos);
    CHECK(json.str().find('\n') == std::string::npos);   // no raw line break survived
}

void testNonEnglishTextIsKept() {
    const std::string turkish = "Ya\xC5\x9Fl\xC4\xB1 Kad\xC4\xB1nlarda";
    JsonWriter json;
    json.beginArray().value(turkish).endArray();
    CHECK(isValidJson(json.str()));
    CHECK(json.str() == "[\"" + turkish + "\"]");        // the bytes are written as they are
}

void testEmptyString() {
    JsonWriter json;
    json.beginObject().key("a").value("").endObject();
    CHECK(json.str() == "{\"a\":\"\"}");
}

}  // namespace

int main() {
    testCheckerItself();
    testSimpleObject();
    testArraysAndNesting();
    testTopLevelArrayAndEmptyObject();
    testNumberTypes();
    testEscaping();
    testNonEnglishTextIsKept();
    testEmptyString();
    return finishTests();
}
