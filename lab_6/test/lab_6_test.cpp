#include "vendor/doctest/doctest.h"

#include <cmath>
#include <iomanip>
#include <limits>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>

#include "canvas.h"
#include "data/circle.h"
#include "data/point_shape.h"
#include "data/rectangle.h"
#include "data/triangle.h"

namespace {
/** 保存按编号组织的完整参数快照，避免哈希遍历顺序影响比较。 */
std::map<std::string, std::string> snapshot(const Canvas& canvas) {
    std::map<std::string, std::string> result;
    for (const Shape* shape : canvas.getShapes()) {
        std::ostringstream output;
        output << std::setprecision(17);
        shape->show(output);
        result.emplace(shape->getId(), output.str());
    }
    return result;
}
}

// 该功能为 lab_6 实现。
/** T1：R01 从 (0,0) 移动 (2,-1)，验证位置、尺寸及失败后的数据保护。 */
TEST_CASE("T1") {
    Canvas canvas("C06");
    REQUIRE(canvas.addShape(std::make_unique<Rectangle>("R01", Point(0, 0), 4, 3)));
    REQUIRE(canvas.addShape(std::make_unique<Circle>("C01", Point(1, 2), 2)));
    REQUIRE(canvas.addShape(std::make_unique<Triangle>(
        "T01", Point(0, 0), Point(3, 0), Point(0, 4))));
    REQUIRE(canvas.addShape(std::make_unique<PointShape>("P01", Point(-4, 3))));
    const auto before = snapshot(canvas);
    REQUIRE(canvas.moveShape("R01", 2, -1));
    const auto* rectangle = dynamic_cast<const Rectangle*>(canvas.findShape("R01"));
    REQUIRE(rectangle != nullptr);
    CHECK(rectangle->getPosition().getX() == doctest::Approx(2));
    CHECK(rectangle->getPosition().getY() == doctest::Approx(-1));
    CHECK(rectangle->getWidth() == 4);
    CHECK(rectangle->getHeight() == 3);
    CHECK(rectangle->getArea() == doctest::Approx(12));
    CHECK(rectangle->getPerimeter() == doctest::Approx(14));
    for (const std::string id : {"C01", "T01", "P01"}) {
        CHECK(snapshot(canvas).at(id) == before.at(id));
    }
    REQUIRE(canvas.moveShape("T01", 2, -1));
    const auto* triangle = dynamic_cast<const Triangle*>(canvas.findShape("T01"));
    REQUIRE(triangle != nullptr);
    CHECK(triangle->getFirst().getX() == 2);
    CHECK(triangle->getFirst().getY() == -1);
    CHECK(triangle->getSecond().getX() == 5);
    CHECK(triangle->getSecond().getY() == -1);
    CHECK(triangle->getThird().getX() == 2);
    CHECK(triangle->getThird().getY() == 3);
    CHECK(triangle->getArea() == doctest::Approx(6));
    REQUIRE(canvas.moveShape("C01", -1, 2));
    CHECK(canvas.findShape("C01")->getPosition().getX() == 0);
    CHECK(canvas.findShape("C01")->getPosition().getY() == 4);
    REQUIRE(canvas.moveShape("P01", 4, -3));
    CHECK(canvas.findShape("P01")->getPosition().getX() == 0);
    CHECK(canvas.findShape("P01")->getPosition().getY() == 0);
    const auto stable = snapshot(canvas);
    CHECK_FALSE(canvas.moveShape("MISSING", 2, -1));
    CHECK(snapshot(canvas) == stable);
    for (double bad : {std::numeric_limits<double>::infinity(),
                       std::numeric_limits<double>::quiet_NaN()}) {
        CHECK_THROWS_AS(canvas.moveShape("R01", bad, 0), std::invalid_argument);
        CHECK_THROWS_AS(canvas.moveShape("T01", 0, bad), std::invalid_argument);
        CHECK(snapshot(canvas) == stable);
    }
    REQUIRE(canvas.moveShape("R01", 0, 0));
    CHECK(snapshot(canvas) == stable);
}

// 该功能为 lab_6 实现。
/** T2：缩放 2 倍，面积为 4 倍，周长为 2 倍；非法比例不改变对象。 */
TEST_CASE("T2") {
    Canvas canvas("C06");
    REQUIRE(canvas.addShape(std::make_unique<Rectangle>("R01", Point(2, -1), 4, 3)));
    REQUIRE(canvas.addShape(std::make_unique<Circle>("C01", Point(2, 1), 2)));
    REQUIRE(canvas.addShape(std::make_unique<Triangle>(
        "T01", Point(1, 2), Point(4, 2), Point(1, 6))));
    REQUIRE(canvas.addShape(std::make_unique<PointShape>("P01", Point(-4, 3))));
    for (const std::string id : {"R01", "C01", "T01", "P01"}) {
        const Shape* shape = canvas.findShape(id);
        REQUIRE(shape != nullptr);
        const Point anchor = shape->getPosition();
        const double area = shape->getArea();
        const double perimeter = shape->getPerimeter();
        const auto before = snapshot(canvas);
        REQUIRE(canvas.scaleShape(id, 2));
        CHECK(shape->getArea() == doctest::Approx(area * 4));
        CHECK(shape->getPerimeter() == doctest::Approx(perimeter * 2));
        CHECK(shape->getPosition().getX() == anchor.getX());
        CHECK(shape->getPosition().getY() == anchor.getY());
        for (const auto& entry : before) {
            if (entry.first != id) CHECK(snapshot(canvas).at(entry.first) == entry.second);
        }
    }
    const auto* rectangle = dynamic_cast<const Rectangle*>(canvas.findShape("R01"));
    const auto* circle = dynamic_cast<const Circle*>(canvas.findShape("C01"));
    const auto* triangle = dynamic_cast<const Triangle*>(canvas.findShape("T01"));
    REQUIRE(rectangle != nullptr);
    REQUIRE(circle != nullptr);
    REQUIRE(triangle != nullptr);
    CHECK(rectangle->getWidth() == 8);
    CHECK(rectangle->getHeight() == 6);
    CHECK(circle->getRadius() == 4);
    CHECK(triangle->getSecond().getX() == 7);
    CHECK(triangle->getSecond().getY() == 2);
    CHECK(triangle->getThird().getX() == 1);
    CHECK(triangle->getThird().getY() == 10);
    const auto stable = snapshot(canvas);
    for (const std::string id : {"R01", "C01", "T01", "P01"}) {
        for (double bad : {0.0, -1.0, std::numeric_limits<double>::infinity(),
                           std::numeric_limits<double>::quiet_NaN()}) {
            CHECK_THROWS_WITH(canvas.scaleShape(id, bad), "缩放比例必须是有限正数");
            CHECK(snapshot(canvas) == stable);
        }
        REQUIRE(canvas.scaleShape(id, 1));
        CHECK(snapshot(canvas) == stable);
    }
    CHECK_FALSE(canvas.scaleShape("MISSING", 2));
    CHECK(snapshot(canvas) == stable);
    REQUIRE(canvas.scaleShape("R01", 0.5));
    CHECK(rectangle->getWidth() == 4);
    CHECK(rectangle->getHeight() == 3);
}

// 该功能为 lab_6 实现。
/** T3：面积升序与两种查询正确，无匹配有提示，查询排序不改变数据。 */
TEST_CASE("T3") {
    Canvas canvas("C06");
    CHECK(canvas.getShapesSortedByArea().empty());
    CHECK(canvas.getShapesByArea(0, 10).empty());
    REQUIRE(canvas.addShape(std::make_unique<Circle>("C01", Point(2, 1), 2)));
    REQUIRE(canvas.addShape(std::make_unique<Rectangle>("R01", Point(0, 0), 4, 3)));
    REQUIRE(canvas.addShape(std::make_unique<Triangle>(
        "T01", Point(0, 0), Point(3, 0), Point(0, 4))));
    REQUIRE(canvas.addShape(std::make_unique<PointShape>("P01", Point(-4, 3))));
    REQUIRE(canvas.addShape(std::make_unique<Rectangle>("R02", Point(1, 1), 2, 3)));
    const auto before = snapshot(canvas);
    const auto ordered = canvas.getShapesSortedByArea();
    REQUIRE(ordered.size() == 5);
    const double expected[] = {0, 6, 6, 12, 4 * std::acos(-1.0)};
    for (std::size_t i = 0; i < ordered.size(); ++i) {
        CHECK(ordered[i]->getArea() == doctest::Approx(expected[i]));
    }
    const auto rectangles = canvas.getShapes("rectangle");
    REQUIRE(rectangles.size() == 2);
    for (const Shape* shape : rectangles) CHECK(shape->getType() == "rectangle");
    CHECK(canvas.getShapes("ellipse").empty());
    std::ostringstream output;
    canvas.show(output, "ellipse");
    CHECK(output.str().find("没有该类型图形：ellipse") != std::string::npos);
    const auto boundary = canvas.getShapesByArea(6, 12);
    REQUIRE(boundary.size() == 3);
    for (const Shape* shape : boundary) {
        CHECK(shape->getArea() >= 6);
        CHECK(shape->getArea() <= 12);
    }
    CHECK(canvas.getShapesByArea(6, 6).size() == 2);
    CHECK(canvas.getShapesByArea(0, 0).size() == 1);
    CHECK(canvas.getShapesByArea(100, 200).empty());
    CHECK_THROWS_AS(canvas.getShapesByArea(-1, 2), std::invalid_argument);
    CHECK_THROWS_AS(canvas.getShapesByArea(12, 6), std::invalid_argument);
    CHECK_THROWS_AS(canvas.getShapesByArea(0, std::numeric_limits<double>::infinity()),
                    std::invalid_argument);
    CHECK_THROWS_AS(canvas.getShapesByArea(std::numeric_limits<double>::quiet_NaN(), 12),
                    std::invalid_argument);
    CHECK(snapshot(canvas) == before);
}
