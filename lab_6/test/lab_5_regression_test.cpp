#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "vendor/doctest/doctest.h"

#include <cmath>
#include <limits>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>

#include "canvas.h"
#include "data/circle.h"
#include "data/point_shape.h"
#include "data/rectangle.h"
#include "data/triangle.h"

// 该功能为 lab_5 实现。
/** T1：矩形 4×3 面积 12、周长 14，统一通过 Shape 指针计算和显示。 */
TEST_CASE("Regression.Lab05.T1") {
    const Rectangle rectangle("R01", Point(0, 0), 4, 3);
    const Shape* shape = &rectangle;
    CHECK(shape->getArea() == doctest::Approx(12));
    CHECK(shape->getPerimeter() == doctest::Approx(14));
    std::ostringstream output;
    shape->show(output);
    CHECK(output.str().find("rectangle R01") != std::string::npos);
    CHECK(output.str().find("面积=12 周长=14") != std::string::npos);
}

// 该功能为 lab_5 实现。
/** T2：半径 2 的圆，面积与周长约 12.57，绝对误差均不超过 0.02。 */
TEST_CASE("Regression.Lab05.T2") {
    const Circle circle("C01", Point(2, 1), 2);
    const Shape* shape = &circle;
    CHECK(std::abs(shape->getArea() - 12.57) <= 0.02);
    CHECK(std::abs(shape->getPerimeter() - 12.57) <= 0.02);
    std::ostringstream output;
    shape->show(output);
    CHECK(output.str().find("circle C01") != std::string::npos);
    CHECK(output.str().find("面积=") != std::string::npos);
    CHECK(output.str().find("周长=") != std::string::npos);
}

// 该功能为 lab_5 实现。
/** T3：3-4-5 三角形面积 6、周长 12，不使用类型 if 选择计算公式。 */
TEST_CASE("Regression.Lab05.T3") {
    const Triangle triangle("T01", Point(0, 0), Point(3, 0), Point(0, 4));
    const Shape* shape = &triangle;
    CHECK(shape->getArea() == doctest::Approx(6));
    CHECK(shape->getPerimeter() == doctest::Approx(12));
    std::ostringstream output;
    shape->show(output);
    CHECK(output.str().find("triangle T01") != std::string::npos);
    CHECK(output.str().find("面积=6 周长=12") != std::string::npos);
}

// 该功能为 lab_5 实现。
/** 其他功能条款与既有功能回归，和老师的固定 T1、T2、T3 分开组织。 */
TEST_CASE("Regression.Lab05.Supplementary") {
    SUBCASE("混合图形总面积和批量显示") {
        Canvas canvas("C05");
        CHECK(canvas.getTotalArea() == 0);
        REQUIRE(canvas.addShape(std::make_unique<Rectangle>("R01", Point(0, 0), 4, 3)));
        REQUIRE(canvas.addShape(std::make_unique<Circle>("C01", Point(2, 1), 2)));
        REQUIRE(canvas.addShape(std::make_unique<Triangle>(
            "T01", Point(0, 0), Point(3, 0), Point(0, 4))));
        REQUIRE(canvas.addShape(std::make_unique<PointShape>("P01", Point(-4, 3))));
        CHECK(canvas.getTotalArea() == doctest::Approx(18 + 4 * std::acos(-1.0)));
        std::ostringstream output;
        canvas.show(output);
        const std::string text = output.str();
        CHECK(text.find("总面积=") != std::string::npos);
        CHECK(text.find("rectangle R01") != std::string::npos);
        CHECK(text.find("circle C01") != std::string::npos);
        CHECK(text.find("triangle T01") != std::string::npos);
        CHECK(text.find("point P01 位置=(-4,3) 面积=0 周长=0") != std::string::npos);
        std::ostringstream filtered;
        canvas.show(filtered, "circle");
        CHECK(filtered.str().find("rectangle R01") == std::string::npos);
        // 分类显示不改变总面积的统计范围。
        CHECK(canvas.getTotalArea() == doctest::Approx(18 + 4 * std::acos(-1.0)));
        REQUIRE(canvas.removeShape("R01"));
        CHECK(canvas.getTotalArea() == doctest::Approx(6 + 4 * std::acos(-1.0)));
        REQUIRE(canvas.updateShape(std::make_unique<Circle>("C01", Point(2, 1), 1)));
        CHECK(canvas.getTotalArea() == doctest::Approx(6 + std::acos(-1.0)));
    }

    SUBCASE("计算与显示不改变原始参数") {
        const Rectangle rectangle("R01", Point(1, 2), 4, 3);
        const Circle circle("C01", Point(2, 1), 2);
        const Triangle triangle("T01", Point(0, 0), Point(3, 0), Point(0, 4));
        for (const Shape* shape : {static_cast<const Shape*>(&rectangle),
                                  static_cast<const Shape*>(&circle),
                                  static_cast<const Shape*>(&triangle)}) {
            std::ostringstream before;
            shape->show(before);
            const double area = shape->getArea();
            const double perimeter = shape->getPerimeter();
            for (int i = 0; i < 3; ++i) {
                CHECK(shape->getArea() == doctest::Approx(area));
                CHECK(shape->getPerimeter() == doctest::Approx(perimeter));
            }
            std::ostringstream after;
            shape->show(after);
            CHECK(after.str() == before.str());
        }
    }

    SUBCASE("非法参数拒绝计算且修改失败保留原对象") {
        const double infinity = std::numeric_limits<double>::infinity();
        CHECK_THROWS_AS(Rectangle("R01", Point(0, 0), 0, 3), std::invalid_argument);
        CHECK_THROWS_AS(Circle("C01", Point(0, 0), -2), std::invalid_argument);
        CHECK_THROWS_AS(Circle("C01", Point(0, 0), infinity), std::invalid_argument);
        CHECK_THROWS_AS(Triangle("T01", Point(0, 0), Point(1, 1), Point(2, 2)),
                        std::invalid_argument);
        CHECK_THROWS_AS(Point(infinity, 0), std::invalid_argument);
        CHECK_THROWS_WITH(Rectangle("R01", Point(0, 0), -1, 3),
                          "矩形宽度和高度必须是有限正数");
        Rectangle rectangle("R01", Point(0, 0), 4, 3);
        Circle circle("C01", Point(2, 1), 2);
        Triangle triangle("T01", Point(0, 0), Point(3, 0), Point(0, 4));
        CHECK_THROWS_AS(rectangle.setSize(4, -1), std::invalid_argument);
        CHECK_THROWS_AS(circle.setRadius(0), std::invalid_argument);
        CHECK_THROWS_AS(triangle.setVertices(Point(0, 0), Point(1, 1), Point(2, 2)),
                        std::invalid_argument);
        CHECK(rectangle.getWidth() == 4);
        CHECK(rectangle.getHeight() == 3);
        CHECK(circle.getRadius() == 2);
        CHECK(triangle.getSecond().getX() == 3);
        CHECK(triangle.getSecond().getY() == 0);
        CHECK(triangle.getThird().getX() == 0);
        CHECK(triangle.getThird().getY() == 4);
    }

    SUBCASE("继承关系和画布既有操作回归") {
        static_assert(std::is_abstract_v<Shape>);
        static_assert(std::has_virtual_destructor_v<Shape>);
        Triangle triangle("T01", Point(0, 0), Point(3, 0), Point(0, 4));
        Shape* shape = &triangle;
        shape->setPosition(Point(2, 3));
        CHECK(shape->getId() == "T01");
        CHECK(triangle.getSecond().getX() == 5);
        CHECK(triangle.getSecond().getY() == 3);
        CHECK(triangle.getThird().getX() == 2);
        CHECK(triangle.getThird().getY() == 7);
        CHECK(shape->getArea() == doctest::Approx(6));
        Canvas canvas("C05");
        REQUIRE(canvas.addShape(std::make_unique<Rectangle>("R01", Point(0, 0), 4, 3)));
        CHECK_FALSE(canvas.addShape(std::make_unique<Circle>("R01", Point(0, 0), 1)));
        CHECK_FALSE(canvas.removeShape("MISSING"));
        CHECK_FALSE(canvas.updateShape(std::make_unique<Circle>("MISSING", Point(0, 0), 1)));
        CHECK(canvas.getShapeCount() == 1);
        const Shape* saved = canvas.findShape("R01");
        REQUIRE(saved != nullptr);
        CHECK(saved->getType() == "rectangle");
        CHECK(saved->getArea() == doctest::Approx(12));
        REQUIRE(canvas.removeShape("R01"));
        CHECK(canvas.findShape("R01") == nullptr);
        CHECK(canvas.getShapeCount() == 0);
        CHECK(canvas.getTotalArea() == 0);
        std::ostringstream output;
        canvas.show(output, "circle");
        CHECK(output.str().find("没有该类型图形") != std::string::npos);
    }
}
