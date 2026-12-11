#ifndef TINYCANVAS_CANVAS_H_
#define TINYCANVAS_CANVAS_H_

#include <algorithm>
#include <cstddef>
#include <memory>
#include <ostream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include <cmath>
#include <iterator>
#include <stdexcept>

#include "shape.h"

// 该功能为 lab4 实现。
/**
 * 按编号管理并独占拥有图形，不依赖任何具体图形类型。
 * map 的键是图形编号的索引副本，遍历顺序不保证与添加顺序一致。
 */
class Canvas {
public:
    /** 使用 NAME 创建空画布。 */
    explicit Canvas(const std::string& name) : name_(name) {}

    /** 返回画布名称的常量引用。 */
    const std::string& getName() const { return name_; }

    /** 返回当前图形数量。 */
    std::size_t getShapeCount() const { return shapes_.size(); }

    // 该功能为 lab_5 实现。
    /** 返回全部图形的面积之和；通过 Shape 接口计算，不改变图形参数。 */
    double getTotalArea() const {
        double total = 0;
        for (const auto& entry : shapes_) {
            total += entry.second->getArea();
        }
        return total;
    }

    /**
     * 接管 SHAPE 的所有权并添加图形，不改变已有图形。
     * @param shape 待加入的对象；调用后不再由调用方拥有。
     * @return 添加成功返回 true；空指针或编号重复时销毁传入对象并返回 false。
     */
    bool addShape(std::unique_ptr<Shape> shape) {
        if (!shape) { return false; }
        const std::string id = shape->getId();
        return shapes_.emplace(id, std::move(shape)).second;
    }

    /**
     * 查找 ID 对应的图形，不修改画布。
     * @param id 待查找的编号。
     * @return 只读指针；不存在时返回 nullptr。删除、替换或销毁对象后指针失效。
     */
    const Shape* findShape(const std::string& id) const {
        const auto it = shapes_.find(id);
        return it == shapes_.end() ? nullptr : it->second.get();
    }

    /**
     * 删除 ID 对应的图形并释放对象。
     * @param id 待删除的编号。
     * @return 删除成功返回 true；不存在时返回 false，画布不变。
     */
    bool removeShape(const std::string& id) { return shapes_.erase(id) != 0; }

    /**
     * 用已构造成功的 SHAPE 替换同编号对象，数量保持不变。
     * @param shape 新对象，调用后由本函数接管；构造校验由具体图形负责。
     * @return 替换成功返回 true；空指针或编号不存在时返回 false，原画布不变。
     */
    bool updateShape(std::unique_ptr<Shape> shape) {
        if (!shape) { return false; }
        const auto it = shapes_.find(shape->getId());
        if (it == shapes_.end()) { return false; }
        it->second = std::move(shape);
        return true;
    }

    // 该功能为 lab_6 实现。
    /**
     * 按位移移动 ID 对应的图形，不影响其他对象。
     * @param id 图形编号。
     * @param dx 有限横向位移。
     * @param dy 有限纵向位移。
     * @return 编号存在且移动成功返回 true；不存在返回 false，画布不变。
     * @throws std::invalid_argument 移动参数非法；原图形不变。
     */
    bool moveShape(const std::string& id, double dx, double dy) {
        const auto it = shapes_.find(id);
        if(it == shapes_.end()){
            return false;
        }
        it->second->move(dx,dy);
        return true;
    }

    // 该功能为 lab_6 实现。
    /**
     * 按比例缩放 ID 对应的图形，不影响其他对象。
     * @param id 图形编号。
     * @param factor 有限正比例。
     * @return 编号存在且缩放成功返回 true；不存在返回 false，画布不变。
     * @throws std::invalid_argument 缩放参数非法；原图形不变。
     */
    bool scaleShape(const std::string& id, double factor) {
        const auto it = shapes_.find(id);
        if(it == shapes_.end()){
            return false;
        }
        it->second->scale(factor);
        return true;
    }

    // 该功能为 lab_6 实现。
    /**
     * 返回面积位于 [MINAREA, MAXAREA] 的图形，不改变画布。
     * @param minArea 有限且非负的面积下界。
     * @param maxArea 有限且不小于 minArea 的面积上界。
     * @return 只读指针列表；无匹配时为空。指针有效期同 getShapes()。
     * @throws std::invalid_argument 查询区间非法。
     */
    std::vector<const Shape*> getShapesByArea(double minArea, double maxArea) const {
        if (!std::isfinite(minArea) || !std::isfinite(maxArea) || minArea < 0 || minArea > maxArea) {
            throw std::invalid_argument("面积区间必须有限且满足 0 <= 下界 <= 上界");
        }
        const auto shapes = getShapes();
        std::vector<const Shape*> result;
        std::copy_if(shapes.begin(),shapes.end(),std::back_inserter(result),[minArea,maxArea](const Shape* shape){
            const double area = shape->getArea();
            return area>=minArea && area <= maxArea;
        });
        return result;
    }

    // 该功能为 lab_6 实现。
    /**
     * 返回全部图形按面积升序排列的只读指针列表。
     * 只排序返回的列表，不改变图形参数；相同面积之间的顺序不作规定。
     * @return 排序后的列表；空画布返回空列表。指针有效期同 getShapes()。
     */
    std::vector<const Shape*> getShapesSortedByArea() const {
        auto result = getShapes();
        std::sort(result.begin(), result.end(),[](const Shape* left, const Shape* right){
            return left->getArea() < right->getArea();
        });
        return result;
    }

    // Lab06 沿用此接口作为类型查询；show(output, type) 已有无匹配提示。
    /**
     * 收集指定 TYPE 的只读图形指针；空字符串表示全部类型。
     * @param type 图形的类型标识，例如 rectangle、circle；默认查询全部。
     * @return 查询结果；无匹配时为空。删除、替换或销毁对象后对应指针失效。
     */
    std::vector<const Shape*> getShapes(const std::string& type = "") const {
        std::vector<const Shape*> result;
        for (const auto& entry : shapes_) {
            if (type.empty() || entry.second->getType() == type) {
                result.push_back(entry.second.get());
            }
        }
        return result;
    }

    /**
     * 显示画布名称、总数量及指定 TYPE 图形的完整信息。
     * @param output 接收显示内容的输出流。
     * @param type 需要显示的类型；默认显示全部，无匹配时输出提示。
     */
    void show(std::ostream& output, const std::string& type = "") const {
        // 该功能为 lab_5 实现。
        output << "画布 " << name_ << " 数量=" << getShapeCount()
               << " 总面积=" << getTotalArea() << '\n';
        const auto matches = getShapes(type);
        if (matches.empty()) {
            output << (type.empty() ? "画布为空" : "没有该类型图形：" + type) << '\n';
        }
        for (const Shape* shape : matches) {
            shape->show(output);
            output << '\n';
        }
    }

private:
    std::string name_;
    std::unordered_map<std::string, std::unique_ptr<Shape>> shapes_;
};

#endif
