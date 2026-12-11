#ifndef TINYCANVAS_TRIANGLE_H_
#define TINYCANVAS_TRIANGLE_H_

#include "../shape.h"

// 该功能为 lab4 实现。
/** 三角形
 * 第一个顶点由 Shape 维护，其他两个顶点作为特有参数。 
 */
class Triangle : public Shape {
public:
    /** 三个顶点必须不共线，否则抛出 std::invalid_argument。 */
    Triangle(const std::string& id, Point first, Point second, Point third)
        : Shape(id, first), second_(second), third_(third) {
        validateVertices(first, second, third);
    }
    std::string getType() const override { return "triangle"; }
    Point getFirst() const { return getPosition(); }
    Point getSecond() const { return second_; }
    Point getThird() const { return third_; }
    double getArea() const override {
        return static_cast<double>(std::abs(cross(getFirst(), second_, third_)) / 2);
    }
    double getPerimeter() const override {
        return distance(getFirst(), second_) + distance(second_, third_)
               + distance(third_, getFirst());
    }

    /** 全部校验成功后更新三个顶点，失败时保持原三角形。 */
    void setVertices(Point first, Point second, Point third) {
        validateVertices(first, second, third);
        Shape::setPosition(first);
        second_ = second;
        third_ = third;
    }
    /** 将基础顶点移到给定位置，同时平移其余顶点。 */
    void setPosition(Point position) override {
        const Point first = getFirst();
        const double dx = position.getX() - first.getX();
        const double dy = position.getY() - first.getY();
        const Point second(second_.getX() + dx, second_.getY() + dy);
        const Point third(third_.getX() + dx, third_.getY() + dy);
        setVertices(position, second, third);
    }
    // 该功能为 lab_6 实现。
    /**
     * 保持第一个顶点不变，按 FACTOR 等比缩放三角形。
     * @param factor 有限正比例。
     * @throws std::invalid_argument 比例或新参数非法；原对象不变。
     */
    void scale(double factor) override {
        if (!std::isfinite(factor) || factor <= 0) {
            throw std::invalid_argument("缩放比例必须是有限正数");
        }
        const Point first = getFirst();
        const Point second = getSecond();
        const Point third = getThird();

        const Point newSecond(
            first.getX() + (second.getX() - first.getX()) * factor,
            first.getY() + (second.getY() - first.getY()) * factor);

        const Point newThird(
            first.getX() + (third.getX() - first.getX()) * factor,
            first.getY() + (third.getY() - first.getY()) * factor);

        setVertices(first, newSecond, newThird);
    }

    void show(std::ostream& output) const override {
        output << "triangle " << getId();
        for (const Point p : {getFirst(), second_, third_}) {
            output << " 顶点=(" << p.getX() << ',' << p.getY() << ')';
        }
        output << " 面积=" << getArea() << " 周长=" << getPerimeter();
    }

private:
    static long double cross(Point a, Point b, Point c) {
        return (static_cast<long double>(b.getX()) - a.getX())
                   * (static_cast<long double>(c.getY()) - a.getY())
             - (static_cast<long double>(b.getY()) - a.getY())
                   * (static_cast<long double>(c.getX()) - a.getX());
    }
    static double distance(Point a, Point b) {
        return std::hypot(a.getX() - b.getX(), a.getY() - b.getY());
    }
    static void validateVertices(Point a, Point b, Point c) {
        const long double value = cross(a, b, c);
        if (!std::isfinite(value) || value == 0) {
            throw std::invalid_argument("三角形顶点必须不共线");
        }
    }
    Point second_;
    Point third_;
};

#endif
