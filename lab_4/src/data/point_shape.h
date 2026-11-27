#ifndef TINYCANVAS_POINT_SHAPE_H_
#define TINYCANVAS_POINT_SHAPE_H_

#include "../shape.h"

// 该功能为 lab4 实现。
/** 
 * 为独立点提供图形接口；Point 本身继续作为坐标值类型。 
 */
class PointShape : public Shape {
public:
    PointShape(const std::string& id, Point position) : Shape(id, position) {}
    std::string getType() const override { return "point"; }
    /** 约定独立点的面积为零。 */
    double getArea() const override { return 0; }
    /** 约定独立点的周长为零。 */
    double getPerimeter() const override { return 0; }
    void show(std::ostream& output) const override {
        const Point p = getPosition();
        output << "point " << getId() << " 位置=(" << p.getX()
               << ',' << p.getY() << ')';
    }
};

#endif
