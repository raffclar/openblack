#!/usr/bin/env python3
# Copyright (c) 2018-2026 openblack developers
#
# Tests of the check of the order of random draws, on made-up sources, then on the real land generator.
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_random_order as check  # noqa: E402


class FindUnorderedDraws(unittest.TestCase):
    def test_two_draws_in_a_product_are_found(self):
        found = check.FindUnorderedDraws(
            'float F(Random& random) {\n  return random.NextUnit() * random.NextUnit();\n}\n'
        )
        self.assertEqual([(2, 2)], [(line, count) for line, count, _ in found])

    def test_two_draws_in_the_arguments_of_a_call_are_found(self):
        found = check.FindUnorderedDraws('void F(Random& random) {\n  Use(random.NextInt(3), random.NextInt(4));\n}\n')
        self.assertEqual(1, len(found))

    def test_a_function_that_takes_the_generator_is_a_draw(self):
        source = (
            'int Pick(Random& random) { return random.NextInt(5); }\n'
            'void F(Random& random) {\n  Use(Pick(random) + random.NextInt(2));\n}\n'
        )
        found = check.FindUnorderedDraws(source)
        self.assertEqual(1, len(found))
        self.assertEqual(3, found[0][0])

    def test_a_lambda_that_draws_is_a_draw(self):
        source = (
            'void F(Random& random) {\n  auto spacingOf = [&]() { return random.NextUnit(); };\n'
            '  float x = spacingOf() * spacingOf();\n}\n'
        )
        self.assertEqual(1, len(check.FindUnorderedDraws(source)))

    def test_draws_in_separate_statements_are_fine(self):
        source = (
            'void F(Random& random) {\n  const float a = random.NextUnit();\n  const float b = random.NextUnit();\n'
            '  Use(a * b);\n}\n'
        )
        self.assertEqual([], check.FindUnorderedDraws(source))

    def test_the_branches_of_a_conditional_are_fine(self):
        source = 'float F(Random& random, bool a) {\n  return a ? random.NextUnit() : random.NextUnit();\n}\n'
        self.assertEqual([], check.FindUnorderedDraws(source))

    def test_the_elements_of_a_braced_list_are_fine(self):
        source = 'void F(Random& random) {\n  const Pair p{.a = random.NextUnit(), .b = random.NextUnit()};\n}\n'
        self.assertEqual([], check.FindUnorderedDraws(source))

    def test_two_draws_in_one_element_of_a_braced_list_are_found(self):
        source = 'void F(Random& random) {\n  const Pair p{.a = random.NextUnit() + random.NextUnit()};\n}\n'
        self.assertEqual(1, len(check.FindUnorderedDraws(source)))

    def test_a_draw_in_a_comment_is_not_counted(self):
        source = 'void F(Random& random) {\n  Use(random.NextUnit()); // random.NextUnit() random.NextUnit()\n}\n'
        self.assertEqual([], check.FindUnorderedDraws(source))


class LandGeneratorSources(unittest.TestCase):
    def test_the_land_generator_has_no_unordered_draws(self):
        root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'components', 'landgen')
        self.assertTrue(check.SourcesOf(root))
        self.assertEqual(0, check.main(['check', root]))


if __name__ == '__main__':
    unittest.main()
