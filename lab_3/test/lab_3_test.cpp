#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "vendor/doctest/doctest.h"

#include "canvas.h"

/**
 * T1 原文：加入 R01、R02 后画布数量 2。
 */
TEST_CASE("T1") {
    Canvas canvas("C01");
    CHECK(canvas.getName() == "C01");
    CHECK(canvas.getShapeCount() == 0);

    REQUIRE(canvas.addRectangle("R01", Rectangle(Point(0, 0), 4, 3)));
    REQUIRE(canvas.addRectangle("R02", Rectangle(Point(2, 1), 2, 2)));

    CHECK(canvas.getShapeCount() == 2);
    CHECK(canvas.getPoints().empty());
    const auto& rectangles = canvas.getRectangles();
    REQUIRE(rectangles.size() == 2);
    CHECK(rectangles[0].first == "R01");
    CHECK(rectangles[1].first == "R02");
    CHECK(canvas.getShapeCount() ==
          canvas.getPoints().size() + rectangles.size());
}

/**
 * T2 原文：按 R01 查找返回其完整信息。
 * 本用例独立准备两个矩形，不依赖 T1 的执行顺序。
 */
TEST_CASE("T2") {
    Canvas canvas("C01");
    REQUIRE(canvas.addRectangle("R01", Rectangle(Point(0, 0), 4, 3)));
    REQUIRE(canvas.addRectangle("R02", Rectangle(Point(2, 1), 2, 2)));

    const Canvas& readOnlyCanvas = canvas;
    const Rectangle* rectangle = readOnlyCanvas.findRectangle("R01");
    REQUIRE(rectangle != nullptr);
    CHECK(rectangle->getPosition().getX() == doctest::Approx(0));
    CHECK(rectangle->getPosition().getY() == doctest::Approx(0));
    CHECK(rectangle->getWidth() == doctest::Approx(4));
    CHECK(rectangle->getHeight() == doctest::Approx(3));
    CHECK(rectangle->getArea() == doctest::Approx(12));
    CHECK(rectangle->getPerimeter() == doctest::Approx(14));
    CHECK(readOnlyCanvas.getShapeCount() == 2);
    REQUIRE(readOnlyCanvas.getRectangles().size() == 2);
    CHECK(readOnlyCanvas.getRectangles()[0].first == "R01");
}

/**
 * T3 原文：删除 R99 应提示不存在，数量仍为 2。
 * 数据层以 false 表示不存在；此处验证返回值及完整状态不变。
 * 面向用户的提示由界面层根据返回值输出，须在界面验收时检查。
 */
TEST_CASE("T3") {
    Canvas canvas("C01");
    REQUIRE(canvas.addRectangle("R01", Rectangle(Point(0, 0), 4, 3)));
    REQUIRE(canvas.addRectangle("R02", Rectangle(Point(2, 1), 2, 2)));
    const auto before = canvas.getRectangles();

    CHECK_FALSE(canvas.removeShape("R99"));

    CHECK(canvas.getName() == "C01");
    CHECK(canvas.getShapeCount() == 2);
    CHECK(canvas.getPoints().empty());
    CHECK(canvas.findRectangle("R99") == nullptr);
    const auto& after = canvas.getRectangles();
    REQUIRE(after.size() == before.size());
    for (std::size_t i = 0; i < before.size(); ++i) {
        INFO("检查删除失败后保留的图形 " << before[i].first);
        CHECK(after[i].first == before[i].first);
        CHECK(after[i].second.getPosition().getX() ==
              doctest::Approx(before[i].second.getPosition().getX()));
        CHECK(after[i].second.getPosition().getY() ==
              doctest::Approx(before[i].second.getPosition().getY()));
        CHECK(after[i].second.getWidth() ==
              doctest::Approx(before[i].second.getWidth()));
        CHECK(after[i].second.getHeight() ==
              doctest::Approx(before[i].second.getHeight()));
    }
    CHECK(canvas.findRectangle("R01") != nullptr);
    CHECK(canvas.findRectangle("R02") != nullptr);
}
