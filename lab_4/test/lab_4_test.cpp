#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "vendor/doctest/doctest.h"

#include <memory>
#include <sstream>
#include <string>
#include <type_traits>

#include "canvas.h"
#include "data/circle.h"
#include "data/rectangle.h"
#include "data/triangle.h"

/**
 * T1 原文：创建 C01、R01、T01 并显示类型。
 */
TEST_CASE("T1") {
    Circle circle("C01", Point(2, 1), 2);
    Rectangle rectangle("R01", Point(0, 0), 4, 3);
    Triangle triangle("T01", Point(0, 0), Point(3, 0), Point(0, 4));

    CHECK(circle.getType() == "circle");
    CHECK(rectangle.getType() == "rectangle");
    CHECK(triangle.getType() == "triangle");

    std::ostringstream output;
    for (const Shape* shape : {static_cast<const Shape*>(&circle),
                              static_cast<const Shape*>(&rectangle),
                              static_cast<const Shape*>(&triangle)}) {
        shape->show(output);
        output << '\n';
    }
    CHECK(output.str().find("circle C01") != std::string::npos);
    CHECK(output.str().find("rectangle R01") != std::string::npos);
    CHECK(output.str().find("triangle T01") != std::string::npos);
}

/**
 * T2 原文：编号、位置等公共字段只在基类维护。
 * 编译期检查派生类直接继承公共访问函数，运行时检查基类与派生类读取一致。
 * 字段是否重复声明仍需结合 shape.h 和各派生类的代码审查。
 */
TEST_CASE("T2") {
    static_assert(std::is_abstract_v<Shape>);
    static_assert(std::has_virtual_destructor_v<Shape>);
    static_assert(std::is_same_v<decltype(&Circle::getId), decltype(&Shape::getId)>);
    static_assert(std::is_same_v<decltype(&Rectangle::getId), decltype(&Shape::getId)>);
    static_assert(std::is_same_v<decltype(&Triangle::getId), decltype(&Shape::getId)>);
    static_assert(std::is_same_v<decltype(&Circle::getPosition), decltype(&Shape::getPosition)>);
    static_assert(std::is_same_v<decltype(&Rectangle::getPosition), decltype(&Shape::getPosition)>);
    static_assert(std::is_same_v<decltype(&Triangle::getPosition), decltype(&Shape::getPosition)>);

    Circle circle("C01", Point(2, 1), 2);
    Rectangle rectangle("R01", Point(0, 0), 4, 3);
    Triangle triangle("T01", Point(0, 0), Point(3, 0), Point(0, 4));
    Shape& circleBase = circle;
    Shape& rectangleBase = rectangle;
    Shape& triangleBase = triangle;

    CHECK(circleBase.getId() == "C01");
    CHECK(rectangleBase.getId() == "R01");
    CHECK(triangleBase.getId() == "T01");
    circleBase.setPosition(Point(5, 6));
    rectangleBase.setPosition(Point(1, 2));
    triangleBase.setPosition(Point(2, 3));

    CHECK(circle.getPosition().getX() == doctest::Approx(5));
    CHECK(circle.getPosition().getY() == doctest::Approx(6));
    CHECK(rectangle.getPosition().getX() == doctest::Approx(1));
    CHECK(rectangle.getPosition().getY() == doctest::Approx(2));
    CHECK(triangle.getFirst().getX() == doctest::Approx(2));
    CHECK(triangle.getFirst().getY() == doctest::Approx(3));
    CHECK(triangle.getSecond().getX() == doctest::Approx(5));
    CHECK(triangle.getSecond().getY() == doctest::Approx(3));
    CHECK(triangle.getThird().getX() == doctest::Approx(2));
    CHECK(triangle.getThird().getY() == doctest::Approx(7));
    CHECK(triangle.getArea() == doctest::Approx(6));
    CHECK(triangle.getPerimeter() == doctest::Approx(12));
}

/**
 * T3 原文：Canvas 可同时保存三类图形。
 * 各用例独立准备数据；哈希容器不保证顺序，因此按编号和类型核对。
 */
TEST_CASE("T3") {
    Canvas canvas("C04");
    REQUIRE(canvas.addShape(std::make_unique<Circle>("C01", Point(2, 1), 2)));
    REQUIRE(canvas.addShape(std::make_unique<Rectangle>("R01", Point(0, 0), 4, 3)));
    REQUIRE(canvas.addShape(std::make_unique<Triangle>(
        "T01", Point(0, 0), Point(3, 0), Point(0, 4))));

    CHECK(canvas.getShapeCount() == 3);
    CHECK(canvas.getShapes().size() == 3);
    const Shape* circle = canvas.findShape("C01");
    const Shape* rectangle = canvas.findShape("R01");
    const Shape* triangle = canvas.findShape("T01");
    REQUIRE(circle != nullptr);
    REQUIRE(rectangle != nullptr);
    REQUIRE(triangle != nullptr);
    CHECK(circle->getType() == "circle");
    CHECK(rectangle->getType() == "rectangle");
    CHECK(triangle->getType() == "triangle");
    CHECK(rectangle->getArea() == doctest::Approx(12));
    CHECK(triangle->getPerimeter() == doctest::Approx(12));

    for (const std::string type : {"circle", "rectangle", "triangle"}) {
        const auto matches = canvas.getShapes(type);
        REQUIRE(matches.size() == 1);
        CHECK(matches[0]->getType() == type);
    }
    CHECK_FALSE(canvas.addShape(std::make_unique<Circle>("R01", Point(0, 0), 1)));
    CHECK(canvas.getShapeCount() == 3);
    CHECK(canvas.findShape("R01")->getType() == "rectangle");
    CHECK_FALSE(canvas.removeShape("MISSING"));
    CHECK(canvas.getShapeCount() == 3);
    REQUIRE(canvas.removeShape("C01"));
    CHECK(canvas.findShape("C01") == nullptr);
    CHECK(canvas.getShapeCount() == 2);
    CHECK(canvas.findShape("R01") != nullptr);
    CHECK(canvas.findShape("T01") != nullptr);

    std::ostringstream output;
    canvas.show(output, "circle");
    CHECK(output.str().find("没有该类型图形") != std::string::npos);
}
