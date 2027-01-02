// Chemfiles, a modern library for chemistry file reading and writing
// Copyright (C) Guillaume Fraux and contributors -- BSD license

#include <catch.hpp>
#include "chemfiles.hpp"
#include "chemfiles/periodic_table.hpp"
#include "chemfiles/utils.hpp"
using namespace chemfiles;

TEST_CASE("Use the Atom type") {
    SECTION("Constructors") {
        auto atom = Atom("H");
        CHECK(atom.name() == "H");
        CHECK(atom.type() == "H");
        CHECK(atom.mass() == 1.008);
        CHECK(atom.charge() == 0);

        atom = Atom();
        CHECK(atom.name() == "");
        CHECK(atom.type() == "");
        CHECK(atom.mass() == 0);
        CHECK(atom.charge() == 0);

        atom = Atom("C1", "C");
        CHECK(atom.name() == "C1");
        CHECK(atom.type() == "C");
        CHECK(atom.mass() == 12.011);
        CHECK(atom.charge() == 0);

        atom = Atom("name only", "");
        CHECK(atom.name() == "name only");
        CHECK(atom.type() == "");
        CHECK(atom.mass() == 0);
        CHECK(atom.charge() == 0);
    }

    SECTION("Set and get properties") {
        Atom atom;
        CHECK(atom.mass() == 0);
        atom.set_mass(14.789);
        CHECK(atom.mass() == 14.789);

        CHECK(atom.charge() == 0);
        atom.set_charge(-2);
        CHECK(atom.charge() == -2);

        CHECK(atom.name() == "");
        atom.set_name("HE22");
        CHECK(atom.name() == "HE22");

        CHECK(atom.type() == "");
        atom.set_type("foo");
        CHECK(atom.type() == "foo");
    }

    SECTION("Elements properties") {
        auto atom = Atom("H");
        CHECK(atom.atomic_number().value() == 1);
        CHECK(atom.full_name().value() == "Hydrogen");
        CHECK(atom.covalent_radius() == 0.37);
        CHECK(atom.vdw_radius() == 1.2);

        atom = Atom();
        CHECK_FALSE(atom.atomic_number());
        CHECK_FALSE(atom.full_name());
        CHECK_FALSE(atom.covalent_radius());
        CHECK_FALSE(atom.vdw_radius());

        atom = Atom("C2");
        CHECK_FALSE(atom.atomic_number());
        CHECK_FALSE(atom.full_name());
        CHECK_FALSE(atom.covalent_radius());
        CHECK_FALSE(atom.vdw_radius());

        atom = Atom("name only", "");
        CHECK_FALSE(atom.atomic_number());
        CHECK_FALSE(atom.full_name());
        CHECK_FALSE(atom.covalent_radius());
        CHECK_FALSE(atom.vdw_radius());

        atom = Atom("ZN");
        CHECK(atom.atomic_number().value() == 30);
        CHECK(atom.full_name().value() == "Zinc");
        CHECK(atom.covalent_radius().value() == 1.31);
        CHECK(atom.vdw_radius().value() == 2.1);

        atom = Atom("zn");
        CHECK(atom.atomic_number().value() == 30);
        CHECK(atom.full_name().value() == "Zinc");
        CHECK(atom.covalent_radius().value() == 1.31);
        CHECK(atom.vdw_radius().value() == 2.1);

        atom = Atom("zN");
        CHECK(atom.atomic_number().value() == 30);
        CHECK(atom.full_name().value() == "Zinc");
        CHECK(atom.covalent_radius().value() == 1.31);
        CHECK(atom.vdw_radius().value() == 2.1);

        atom = Atom("c");
        CHECK(atom.atomic_number().value() == 6);
        CHECK(atom.full_name().value() == "Carbon");
        CHECK(atom.covalent_radius().value() == 0.77);
        CHECK(atom.vdw_radius().value() == 1.7);
    }

    SECTION("Properties") {
        auto atom = Atom("H");
        atom.set("foo", 35);
        atom.set("bar", false);

        CHECK(atom.get("foo")->as_double() == 35.0);
        CHECK(atom.get("bar")->as_bool() == false);

        atom.set("foo", "test");
        CHECK(atom.get("foo")->as_string() == "test");
        CHECK_FALSE(atom.get("not here"));

        // Iterate over all properties
        atom.set("buzz", 22);
        atom.set("fizz", Vector3D(1, 2, 3));

        auto expected = std::vector<std::tuple<std::string, Property>>{
            std::tuple<std::string, Property>{"bar", false},
            std::tuple<std::string, Property>{"buzz", 22},
            std::tuple<std::string, Property>{"fizz", Vector3D(1, 2, 3)},
            std::tuple<std::string, Property>{"foo", "test"},
        };
        size_t i = 0;
        for(auto it: *atom.properties()) {
            CHECK(it.first == std::get<0>(expected[i]));
            CHECK(it.second == std::get<1>(expected[i]));
            i += 1;
        }

        // Typed access to properties
        CHECK(atom.get<Property::BOOL>("bar").value() == false);
        CHECK_FALSE(atom.get<Property::STRING>("bar"));
        CHECK_FALSE(atom.get<Property::DOUBLE>("bar"));
        CHECK_FALSE(atom.get<Property::VECTOR3D>("bar"));

        CHECK(atom.get<Property::STRING>("foo").value() == "test");
        CHECK_FALSE(atom.get<Property::BOOL>("foo"));
        CHECK_FALSE(atom.get<Property::DOUBLE>("foo"));
        CHECK_FALSE(atom.get<Property::VECTOR3D>("foo"));

        CHECK(atom.get<Property::DOUBLE>("buzz").value() == 22);
        CHECK_FALSE(atom.get<Property::BOOL>("buzz"));
        CHECK_FALSE(atom.get<Property::STRING>("buzz"));
        CHECK_FALSE(atom.get<Property::VECTOR3D>("buzz"));

        CHECK(atom.get<Property::VECTOR3D>("fizz").value() == Vector3D(1, 2, 3));
        CHECK_FALSE(atom.get<Property::BOOL>("fizz"));
        CHECK_FALSE(atom.get<Property::STRING>("fizz"));
        CHECK_FALSE(atom.get<Property::DOUBLE>("fizz"));
    }
}

TEST_CASE("Periodic table lookup") {
    SECTION("All entries and case variants") {
        for (const auto& entry : PERIODIC_TABLE) {
            const auto& key = entry.first;
            auto found = find_in_periodic_table(key);
            REQUIRE(found);
            CHECK(&(*found) == &entry.second);

            if (key.size() == 1) {
                std::string lower(1, to_ascii_lowercase(key[0]));
                auto lower_found = find_in_periodic_table(lower);
                REQUIRE(lower_found);
                CHECK(&(*lower_found) == &entry.second);
            } else if (key.size() == 2) {
                const char c0_up = to_ascii_uppercase(key[0]);
                const char c0_lo = to_ascii_lowercase(key[0]);
                const char c1_up = to_ascii_uppercase(key[1]);
                const char c1_lo = to_ascii_lowercase(key[1]);
                for (const std::string& variant : {
                    std::string{c0_up, c1_up},
                    std::string{c0_lo, c1_lo},
                    std::string{c0_lo, c1_up},
                }) {
                    auto var_found = find_in_periodic_table(variant);
                    REQUIRE(var_found);
                    CHECK(&(*var_found) == &entry.second);
                }
            }
        }
    }

    SECTION("Exhaustive 1-byte and 2-byte parity with PERIODIC_TABLE") {
        auto reference_lookup = [](const std::string& type) -> const AtomicData* {
            std::string key = type;
            if (key.size() == 1) {
                key[0] = to_ascii_uppercase(key[0]);
            } else if (key.size() == 2) {
                key[0] = to_ascii_uppercase(key[0]);
                key[1] = to_ascii_lowercase(key[1]);
            }
            auto it = PERIODIC_TABLE.find(key);
            return it == PERIODIC_TABLE.end() ? nullptr : &it->second;
        };

        CHECK_FALSE(find_in_periodic_table(""));

        for (int a = 0; a < 256; ++a) {
            std::string s(1, static_cast<char>(a));
            auto got = find_in_periodic_table(s);
            const auto* expected = reference_lookup(s);
            CHECK((got ? &(*got) : nullptr) == expected);
        }

        for (int a = 0; a < 256; ++a) {
            for (int b = 0; b < 256; ++b) {
                std::string s;
                s.push_back(static_cast<char>(a));
                s.push_back(static_cast<char>(b));
                auto got = find_in_periodic_table(s);
                const auto* expected = reference_lookup(s);
                CHECK((got ? &(*got) : nullptr) == expected);
            }
        }
    }

    SECTION("Three-character and longer names") {
        auto uut = find_in_periodic_table("Uut");
        REQUIRE(uut);
        CHECK(uut->number.value() == 113);
        auto uup = find_in_periodic_table("Uup");
        REQUIRE(uup);
        CHECK(uup->number.value() == 115);
        auto uus = find_in_periodic_table("Uus");
        REQUIRE(uus);
        CHECK(uus->number.value() == 117);
        auto uuo = find_in_periodic_table("Uuo");
        REQUIRE(uuo);
        CHECK(uuo->number.value() == 118);

        // Length > 2 lookups are case-sensitive in chemfiles
        CHECK_FALSE(find_in_periodic_table("uut"));
        CHECK_FALSE(find_in_periodic_table("UUT"));
        CHECK_FALSE(find_in_periodic_table("uuo"));
        CHECK_FALSE(find_in_periodic_table("UUO"));
        CHECK_FALSE(find_in_periodic_table("Uux"));
        CHECK_FALSE(find_in_periodic_table("HW1"));
        CHECK_FALSE(find_in_periodic_table("CG1"));
        CHECK_FALSE(find_in_periodic_table("UuoX"));
        CHECK_FALSE(find_in_periodic_table("DUMMY"));
    }
}
