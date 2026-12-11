#ifndef TINYCANVAS_SHAPE_H_
#define TINYCANVAS_SHAPE_H_

#include <ostream>
#include <stdexcept>
#include <string>
#include "data/point.h"

// 该功能为 lab4 实现。
/**
 * 统一维护图形编号、基础位置和几何查询接口。
 * 矩形位置为左下角，圆为圆心，三角形为第一个顶点。
 */
class Shape {
public:
    /** 通过基类指针销毁图形时，正确释放实际派生对象。 */
    virtual ~Shape() = default;

    /** 返回只读编号；图形加入画布后不提供改号接口。 */
    const std::string& getId() const { return id_; }
    /** 返回基础位置的常量引用。 */
    const Point& getPosition() const { return position_; }
    /** 修改基础位置；多顶点图形可重写以维护其他顶点。 */
    virtual void setPosition(Point position) { position_ = position; }

    // 该功能为 lab_6 实现。
    /**
     * 将图形沿横向 DX、纵向 DY 平移，编号与尺寸保持不变。
     * @param dx 有限的横向位移。
     * @param dy 有限的纵向位移。
     * @throws std::invalid_argument 位移或移动后的坐标非法；原图形不变。
     */
    virtual void move(double dx, double dy) {
        if(!std::isfinite(dx) || !std::isfinite(dy)){
            throw std::invalid_argument("移动距离必须是有限数值");
        }
        const Point& position = getPosition();
        const Point newPosition(position.getX() + dx, position.getY() + dy);
        setPosition(newPosition);
    }

    // 该功能为 lab_6 实现。
    /**
     * 按 FACTOR 等比缩放，编号不变；具体几何行为由派生类实现。
     * 本项目约定基础位置固定，此缩放中心并非老师指定的硬性要求。
     * @param factor 有限正比例；缩放后面积为原来的 factor² 倍。
     * @throws std::invalid_argument 比例或缩放后的参数非法；原图形不变。
     */
    virtual void scale(double factor) = 0;

    /** 返回稳定的类型标识，供分类查询与显示使用。 */
    virtual std::string getType() const = 0;
    /** 返回面积，不修改对象。 */
    virtual double getArea() const = 0;
    /** 返回周长，不修改对象。 */
    virtual double getPerimeter() const = 0;
    /** 将类型、编号及完整参数写入指定输出流。 */
    virtual void show(std::ostream& output) const = 0;

protected:
    /** 初始化公共字段；空白编号抛出 std::invalid_argument。 */
    Shape(const std::string& id, Point position)
        : id_(id), position_(position) {
        if (id.find_first_not_of(" \t\n\r\f\v") == std::string::npos) {
            throw std::invalid_argument("图形编号不能为空");
        }
    }

private:
    std::string id_;
    Point position_;
};

#endif
