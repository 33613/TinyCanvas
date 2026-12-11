#ifndef TINYCANVAS_RECTANGLE_H_
#define TINYCANVAS_RECTANGLE_H_

#include "../shape.h"

// 该功能为 lab4 实现。
/** 矩形
 * 编号和左下角位置由 Shape 维护。 
 */
class Rectangle : public Shape {
public:
    /** 使用编号、左下角与有限正尺寸构造矩形。 */
    Rectangle(const std::string& id, Point position, double width, double height)
        : Shape(id, position), width_(width), height_(height) {
        validateSize(width, height);
    }
    std::string getType() const override { return "rectangle"; }
    double getWidth() const { return width_; }
    double getHeight() const { return height_; }
    double getArea() const override { return width_ * height_; }
    double getPerimeter() const override { return 2 * (width_ + height_); }

    /** 更新宽高；任一尺寸非法时抛出异常，原尺寸不变。 */
    void setSize(double width, double height) {
        validateSize(width, height);
        width_ = width;
        height_ = height;
    }
    // 该功能为 lab_6 实现。
    /**
     * 保持左下角不变，按 FACTOR 等比缩放宽高。
     * @param factor 有限正比例。
     * @throws std::invalid_argument 比例或新参数非法；原对象不变。
     */
    void scale(double factor) override {
        if(!std::isfinite(factor) || factor <= 0){
            throw std::invalid_argument("缩放比例必须是有限正数");
        }
        setSize(getWidth() * factor, getHeight() * factor);
    }

    void show(std::ostream& output) const override {
        const Point p = getPosition();
        output << "rectangle " << getId() << " 位置=(" << p.getX()
               << ',' << p.getY() << ") 宽度=" << width_ << " 高度=" << height_
               << " 面积=" << getArea() << " 周长=" << getPerimeter();
    }

private:
    static void validateSize(double width, double height) {
        if (!std::isfinite(width) || !std::isfinite(height) || width <= 0 || height <= 0) {
            throw std::invalid_argument("矩形宽度和高度必须是有限正数");
        }
    }
    double width_;
    double height_;
};

#endif
