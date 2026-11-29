#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN

#include <doctest.h>

#include <citcpp/citcpp.hpp>

namespace {

// Parameters A (3 values), B (3 values), C (2 values) and, if requested, D
// (1 value), constrained by A = a0 => B != b0 and C = c1 => A != a1, so that
//   (A, B): 9 - 1 = 8 valid pairs,
//   (A, C): 6 - 1 = 5 valid pairs,
//   (B, C): 6 valid pairs,
//   (A, B, C): 18 - 2 - 3 = 13 valid triples,
//   (A, D): 3 and (C, D): 2 valid pairs.
citcpp::model create_constrained_model(bool with_constraints,
                                       bool with_single_value_param = false) {
  using namespace citcpp;

  model model;
  model.add_parameter(parameter()
                          .type(parameter_type::ENUM)
                          .name("A")
                          .values({{"a0"}, {"a1"}, {"a2"}}));
  model.add_parameter(parameter()
                          .type(parameter_type::ENUM)
                          .name("B")
                          .values({{"b0"}, {"b1"}, {"b2"}}));
  model.add_parameter(parameter()
                          .type(parameter_type::ENUM)
                          .name("C")
                          .values({{"c0"}, {"c1"}}));
  if (with_single_value_param) {
    model.add_parameter(
        parameter().type(parameter_type::ENUM).name("D").values({{"d0"}}));
  }

  if (with_constraints) {
    model.add_constraint(std::make_shared<implication>(
        std::make_shared<enum_proposition>(parameter_reference("A"),
                                           relational_operator::EQ, "a0"),
        std::make_shared<enum_proposition>(parameter_reference("B"),
                                           relational_operator::NEQ, "b0")));
    model.add_constraint(std::make_shared<implication>(
        std::make_shared<enum_proposition>(parameter_reference("C"),
                                           relational_operator::EQ, "c1"),
        std::make_shared<enum_proposition>(parameter_reference("A"),
                                           relational_operator::NEQ, "a1")));
  }

  return model;
}

citcpp::relation create_relation(const citcpp::model& model,
                                 std::string_view name,
                                 std::vector<std::string> param_names,
                                 unsigned int interaction_strength) {
  using namespace citcpp;

  relation rel;
  rel.set_name(name);
  for (const auto& param_name : param_names) {
    for (const auto& param : model.get_parameters()) {
      if (param_name == param.get_name()) {
        rel.add_parameter(param);
      }
    }
  }
  rel.set_interaction_strength(interaction_strength);

  return rel;
}

void check_completed(const citcpp::cagen_exec_result& result) {
  CHECK(result.get_result_code() == citcpp::cagen_exec_result::
                                        cagen_result_code::
                                            COVERING_ARRAY_GENERATION_COMPLETED);
  CHECK(result.get_lower_bound_number_of_tests() <=
        result.get_result().get_list_of_tests().size());
}

unsigned long long ipog_lower_bound(const citcpp::model& model, int t) {
  using namespace citcpp;

  auto handle = compute_covering_array_ipog(model, t);
  auto f = handle->get_test_set();
  const cagen_exec_result result(f.get());
  check_completed(result);

  return result.get_lower_bound_number_of_tests();
}

}  // namespace

TEST_CASE("cagen ipog, lower bound of the number of tests, unconstrained") {
  const citcpp::model model{create_constrained_model(false)};

  CHECK(ipog_lower_bound(model, 1) == 3);
  CHECK(ipog_lower_bound(model, 2) == 9);
  CHECK(ipog_lower_bound(model, 3) == 18);
}

TEST_CASE("cagen ipog, lower bound of the number of tests, constrained") {
  const citcpp::model model{create_constrained_model(true)};

  CHECK(ipog_lower_bound(model, 1) == 3);
  // (A, B) is decided when the test set is initialized, (A, C) and (B, C)
  // when C is added.
  CHECK(ipog_lower_bound(model, 2) == 8);
  CHECK(ipog_lower_bound(model, 3) == 13);
}

TEST_CASE("cagen ipog, lower bound of the number of tests, relations") {
  using namespace citcpp;

  {
    model model{create_constrained_model(true)};
    model.add_relation(create_relation(model, "R1", {"A", "C"}, 2));
    model.add_relation(create_relation(model, "R2", {"B", "C"}, 2));
    CHECK(ipog_lower_bound(model, -1) == 6);
  }
  {
    model model{create_constrained_model(true)};
    model.add_relation(create_relation(model, "R1", {"A", "C"}, 2));
    model.add_relation(create_relation(model, "R2", {"A", "B", "C"}, 3));
    CHECK(ipog_lower_bound(model, -1) == 13);
  }
  {
    // A parameter with a single value.
    model model{create_constrained_model(true, true)};
    model.add_relation(create_relation(model, "R1", {"A", "D"}, 2));
    model.add_relation(create_relation(model, "R2", {"C", "D"}, 2));
    CHECK(ipog_lower_bound(model, -1) == 3);
  }
}

TEST_CASE("cagen ipog, lower bound of the number of tests, extending tests") {
  using namespace citcpp;

  const model model{create_constrained_model(true)};
  test_set seed;
  for (const auto& param : model.get_parameters()) {
    seed.add_parameter(param);
  }
  seed.get_list_of_tests().push_back({2, 1, 0});

  for (int t = 1; t <= 3; ++t) {
    auto handle = compute_covering_array_ipog(model, seed, t);
    auto f = handle->get_test_set();
    const cagen_exec_result result(f.get());
    check_completed(result);
    CHECK(result.get_lower_bound_number_of_tests() ==
          (t == 1 ? 3 : (t == 2 ? 8 : 13)));
  }
}
