#include "geometry/StudioGerberView.h"
#include <QLineF>
#include <QRegularExpression>
#include <cmath>
#include <optional>

namespace pt {
GerberPlot GerberPlot::parse(const QByteArray& bytes) {
    qsizetype line = 0;
    const auto fail = [&](QString reason) {
        GerberPlot rejected;
        rejected.error = QStringLiteral("Gerber 第 %1 行：").arg(line) + reason;
        return rejected;
    };
    if (bytes.size() > maxBytes || bytes.count('\n') > 120000) return fail(QStringLiteral("文件超过 4 MiB 或 12 万行。"));
    static const QRegularExpression toolPattern(QStringLiteral(R"(^%ADD([1-9][0-9]{1,2})([CRO]),([0-9]{1,4}(?:\.[0-9]{1,6})?)(?:X([0-9]{1,4}(?:\.[0-9]{1,6})?))?\*%$)"));
    static const QRegularExpression formatPattern(QStringLiteral(R"(^%FS([LT])([AI])X([1-4])([1-6])Y\3\4\*%$)"));
    static const QRegularExpression codePattern(QStringLiteral(R"(^(?:G54)?D([1-9][0-9]{1,2})\*$)"));
    static const QRegularExpression pointPattern(QStringLiteral(R"(^X(-?[0-9]{1,10})Y(-?[0-9]{1,10})(?:I(-?[0-9]{1,10})J(-?[0-9]{1,10}))?D0([123])\*$)"));
    GerberPlot plot;
    bool format = false, started = false, dark = true, end = false, circular = false, multi = false;
    int code = 0;
    double unit = 0;
    qint64 rawX = 0, rawY = 0, divisor = 1;
    qint64 fromX=0, fromY=0;
    std::optional<QPointF> position;
    for (auto row : bytes.split('\n')) {
        ++line;
        if (row.endsWith('\r')) row.chop(1);
        if (row.isEmpty()) continue;
        if (end || row.size() > 1024) return fail(QStringLiteral("结束符后还有内容或单行过长。"));
        for (const auto ch : row) if (ch < 32 || ch > 126) return fail(QStringLiteral("仅支持可打印 ASCII。"));
        if (row.startsWith("G04 ") && row.endsWith('*') && row.count('*') == 1) continue;
        if (!format) {
            const auto fs=formatPattern.match(QString::fromLatin1(row));
            if (!fs.hasMatch()) return fail(QStringLiteral("需要明确声明的 FS 格式：前导或后导抑零、绝对或增量，双轴相同的 1–4 位整数及 1–6 位小数。"));
            plot.trailing=fs.captured(1)==QStringLiteral("T");
            plot.incremental=fs.captured(2)==QStringLiteral("I");
            plot.integerDigits=fs.captured(3).toInt();
            plot.fractionalDigits=fs.captured(4).toInt();
            for (int i=0; i<plot.fractionalDigits; ++i) divisor*=10;
            format = true;
            continue;
        }
        if (!unit) {
            if (row != "%MOMM*%" && row != "%MOIN*%") return fail(QStringLiteral("缺少明确的毫米或英寸声明。"));
            plot.metric = row == "%MOMM*%";
            unit = plot.metric ? 1.0 : 25.4;
            continue;
        }
        const auto text = QString::fromLatin1(row);
        if (!started && row.startsWith("%ADD")) {
            const auto match = toolPattern.match(text);
            if (!match.hasMatch()) return fail(QStringLiteral("不支持此光圈定义。"));
            const int id = match.captured(1).toInt();
            const auto shape = match.captured(2).at(0);
            const double w = match.captured(3).toDouble()*unit;
            const double h = match.hasCaptured(4) ? match.captured(4).toDouble()*unit : w;
            if (plot.tools.contains(id) || (shape == 'C') == match.hasCaptured(4) || w <= 0 || h <= 0 || w > 2000 || h > 2000)
                return fail(QStringLiteral("光圈重号、尺寸不合法或含未支持的开孔。"));
            plot.tools.insert(id,{shape,w,h});
            plot.definitions+=row+"\r\n";
            continue;
        }
        if (row == "%LPD*%" || row == "%LPC*%") {
            dark = row == "%LPD*%";
            if (!started && !dark) return fail(QStringLiteral("首个极性必须为绘制。"));
            started = true;
            continue;
        }
        if (!started) return fail(QStringLiteral("缺少图层极性或存在未支持的参数。"));
        if (row == "M02*") { end = true; continue; }
        if (row == "G01*") { circular = false; continue; }
        if (row == "G75*") { multi = true; continue; }
        if (row == "G03*" && multi) { circular = true; continue; }
        if (const auto select = codePattern.match(text); select.hasMatch()) {
            code = select.captured(1).toInt();
            if (!plot.tools.contains(code)) return fail(QStringLiteral("使用了未定义的光圈。"));
            continue;
        }
        const auto cmd = pointPattern.match(text);
        if (!cmd.hasMatch() || !code) return fail(QStringLiteral("未知命令、缺少光圈或坐标不完整。"));
        qint64 coordinates[4]={};
        const int digits=plot.integerDigits+plot.fractionalDigits;
        for (int i=0; i<4 && cmd.hasCaptured(i+1); ++i) {
            const auto field=cmd.capturedView(i+1);
            const int length=int(field.size())-(field.startsWith('-') ? 1 : 0);
            if (length>digits) return fail(QStringLiteral("坐标位数超过 FS 声明。"));
            coordinates[i]=field.toLongLong();
            if (plot.trailing) for (int j=length; j<digits; ++j) coordinates[i]*=10;
        }
        // 增量只作用于终点。I/J 在两种模式下均相对于本次起点。
        rawX=coordinates[0]+(plot.incremental ? rawX : 0);
        rawY=coordinates[1]+(plot.incremental ? rawY : 0);
        if (qAbs(rawX)>=10000*divisor || qAbs(rawY)>=10000*divisor)
            return fail(QStringLiteral("累计坐标超出四位整数范围。"));
        const auto mm=[&](qint64 n) { return double(n)*unit/double(divisor); };
        const QPointF to(mm(rawX),mm(rawY));
        const int operation = cmd.captured(5).toInt();
        if (cmd.hasCaptured(3) != (operation == 1 && circular)) return fail(QStringLiteral("圆心参数与绘制方式不符。"));
        if (operation!=1 && position) plot.lightOff+=QLineF(*position,to).length();
        const qint64 factor=1000000/divisor;
        const auto x=rawX*factor, y=rawY*factor;
        const auto startX=fromX, startY=fromY;
        fromX=x;
        fromY=y;
        if (operation == 2) { position = to; continue; }
        if (plot.marks.size() >= 30000) return fail(QStringLiteral("图元超过 30000 个。"));
        auto& tool = plot.tools[code];
        QPainterPath area;
        if (operation == 3) {
            const QRectF box(to.x()-tool.width/2,to.y()-tool.height/2,tool.width,tool.height);
            if (tool.shape == 'C') area.addEllipse(box);
            else if (tool.shape == 'R') area.addRect(box);
            else {
                const auto r = qMin(tool.width,tool.height)/2;
                area.addRoundedRect(box,r,r);
            }
            ++tool.flashes;
        } else {
            if (!position || tool.shape != 'C' || *position == to) return fail(QStringLiteral("仅支持有起点、非零长的圆光圈描线。"));
            QPainterPath centerline(*position);
            if (!circular) {
                plot.lightOn+=QLineF(*position,to).length();
                centerline.lineTo(to);
                ++tool.lines;
            } else {
                const QPointF offset(mm(coordinates[2]),mm(coordinates[3]));
                const auto center = *position + offset;
                const double radius = std::hypot(offset.x(),offset.y());
                if (!radius || (offset.x() && offset.y()) || (to-center-QPointF(offset.y(),-offset.x())).manhattanLength() > 1e-7)
                    return fail(QStringLiteral("仅支持逆时针整象限圆弧。"));
                const auto angle = std::atan2(offset.y(),-offset.x())*180/std::acos(-1.0);
                centerline.arcTo(center.x()-radius,center.y()-radius,2*radius,2*radius,angle,-90);
                plot.lightOn+=radius*std::acos(-1.0)/2;
                ++tool.arcs;
            }
            QPainterPathStroker stroker;
            stroker.setWidth(tool.width);
            stroker.setCapStyle(Qt::RoundCap);
            area = stroker.createStroke(centerline);
        }
        plot.bounds = plot.bounds.united(area.boundingRect());
        const auto kind=operation==3 ? PlotKind::Flash : circular ? PlotKind::Arc : PlotKind::Line;
        plot.operations.append({code,dark,kind,operation==3 ? x : startX,operation==3 ? y : startY,
                                x,y,coordinates[2]*factor,coordinates[3]*factor});
        plot.marks.append({code,dark,std::move(area)});
        position = to;
    }
    if (!end || plot.marks.isEmpty() || !plot.bounds.isValid()) return fail(QStringLiteral("没有可显示图元或文件未完整结束。"));
    return plot;
}

qint64 GerberPlot::snap(qint64 value, qint64 step) {
    if (step<1 || step>10000000000LL || value<=-10000000000LL || value>=10000000000LL) return value;
    const auto rounded=(qAbs(value)+step/2)/step*step;
    return value<0 ? -rounded : rounded;
}

QList<PlotOperation> GerberPlot::atOrigin() const {
    if (operations.isEmpty()) return {};
    qint64 left=operations.first().x, bottom=operations.first().y;
    // 整象限圆弧的中心线极值均在端点，不把光圈半径算入基准。
    for (const auto& op : operations) {
        left=qMin(left,qMin(op.x,op.endX));
        bottom=qMin(bottom,qMin(op.y,op.endY));
    }
    auto result=operations;
    for (auto& op : result) {
        op.x-=left; op.endX-=left;
        op.y-=bottom; op.endY-=bottom;
    }
    return result;
}

QList<int> GerberPlot::matchingOperations(int index) const {
    QList<int> matches;
    if (index<0 || index>=operations.size()) return matches;
    const auto& reference=operations[index];
    for (int n=0; n<operations.size(); ++n) {
        const auto& op=operations[n];
        if (op.aperture==reference.aperture && op.dark==reference.dark
            && (op.kind==PlotKind::Flash)==(reference.kind==PlotKind::Flash)) matches.append(n);
    }
    return matches;
}

bool PlotOperation::operator==(const PlotOperation& o) const {
    return aperture==o.aperture && dark==o.dark && kind==o.kind && x==o.x && y==o.y
        && endX==o.endX && endY==o.endY && i==o.i && j==o.j;
}

GerberPlot GerberPlot::rebuild(const QList<PlotOperation>& edits, QByteArray* output, PlotFormat format) const {
    output->clear();
    GerberPlot rejected;
    if (!error.isEmpty() || edits.isEmpty() || edits.size()>30000 || definitions.isEmpty()) {
        rejected.error=QStringLiteral("需要有效光圈和 1–30000 个光绘图元。");
        return rejected;
    }
    if (format.integers<1 || format.integers>4 || format.decimals<1 || format.decimals>6) {
        rejected.error=QStringLiteral("整数位须为 1–4，小数位须为 1–6。");
        return rejected;
    }
    const bool mm=metric!=format.changeUnit;
    const auto convert=[&](qint64& value) {
        if (value<=-10000000000LL || value>=10000000000LL) return false;
        if (!format.changeUnit) return true;
        const int denominator=metric ? 127 : 5;
        if (value%denominator) return false;
        value=value/denominator*(metric ? 5 : 127);
        return value>-10000000000LL && value<10000000000LL;
    };
    QByteArray apertures=definitions;
    if (format.changeUnit) {
        apertures.clear();
        for (auto it=tools.cbegin(); it!=tools.cend(); ++it) {
            qint64 x=qRound64(it->width*1e6/(metric ? 1 : 25.4));
            qint64 y=qRound64(it->height*1e6/(metric ? 1 : 25.4));
            if (!convert(x) || !convert(y)) {
                rejected.error=QStringLiteral("光圈 D%1 无法用目标单位精确表示。").arg(it.key());
                return rejected;
            }
            const auto size=[](qint64 n) { return QByteArray::number(n/1000000)+'.'+QByteArray::number(n%1000000).rightJustified(6,'0'); };
            apertures+="%ADD"+QByteArray::number(it.key())+it->shape.toLatin1()+','+size(x);
            if (it->shape!='C') apertures+='X'+size(y);
            apertures+="*%\r\n";
        }
    }
    const auto digits=QByteArray::number(format.integers)+QByteArray::number(format.decimals);
    QByteArray data="G04 PT Renew review copy*\r\n%FS";
    data+=format.zeros==PlotZeros::Trailing ? 'T' : 'L';
    data+=format.incremental ? 'I' : 'A';
    data+='X'+digits+'Y'+digits+"*%\r\n";
    data+=mm ? "%MOMM*%\r\n" : "%MOIN*%\r\n";
    data+=apertures+"%LPD*%\r\n";
    const int width=format.integers+format.decimals;
    qint64 step=1;
    for (int i=format.decimals; i<6; ++i) step*=10;
    const auto number=[&](qint64 n) {
        auto word=QByteArray::number(qAbs(n)/step);
        if (n%step || word.size()>width) rejected.error=QStringLiteral("坐标或增量不能由所选位数精确表示。请增加位数或改用绝对坐标。");
        if (format.zeros!=PlotZeros::Leading) word=word.rightJustified(width,'0');
        if (format.zeros==PlotZeros::Trailing) while (word.size()>1 && word.endsWith('0')) word.chop(1);
        return n<0 ? '-'+word : word;
    };
    qint64 previousX=0,previousY=0;
    bool positioned=false;
    const auto point=[&](qint64 x,qint64 y) {
        const auto result='X'+number(format.incremental ? x-previousX : x)+'Y'+number(format.incremental ? y-previousY : y);
        previousX=x; previousY=y; positioned=true;
        return result;
    };
    int code=0;
    bool polarity=true;
    QList<PlotOperation> expected;
    for (auto op : edits) {
        for (auto* coordinate : {&op.x,&op.y,&op.endX,&op.endY,&op.i,&op.j}) {
            if (!convert(*coordinate)) {
                rejected.error=QStringLiteral("坐标越界或无法精确换算为目标单位。");
                return rejected;
            }
        }
        expected.append(op);
        if (polarity!=op.dark) {
            polarity=op.dark;
            data+=polarity ? "%LPD*%\r\n" : "%LPC*%\r\n";
        }
        if (code!=op.aperture) {
            code=op.aperture;
            if (format.useG54) data+="G54";
            data+='D'+QByteArray::number(code)+"*\r\n";
        }
        if (op.kind==PlotKind::Flash) {
            data+=point(op.x,op.y)+"D03*\r\n";
        } else {
            data+="G01*\r\n";
            if (!format.omitStationary || !positioned || op.x!=previousX || op.y!=previousY)
                data+=point(op.x,op.y)+"D02*\r\n";
            if (op.kind==PlotKind::Arc) data+="G75*\r\nG03*\r\n";
            data+=point(op.endX,op.endY);
            if (op.kind==PlotKind::Arc) data+='I'+number(op.i)+'J'+number(op.j);
            data+="D01*\r\n";
            if (op.kind==PlotKind::Arc) data+="G01*\r\n";
        }
        if (!rejected.error.isEmpty()) return rejected;
    }
    data+="M02*\r\n";
    if (!format.crlf) data.replace("\r\n","\n");
    auto result=parse(data);
    if (!result.error.isEmpty()) return result;
    if (result.operations!=expected || result.definitions!=apertures || result.metric!=mm) {
        rejected.error=QStringLiteral("光绘重读与编辑图元不一致。该次变更未应用。");
        return rejected;
    }
    *output=std::move(data);
    return result;
}

PlotBlock preparePlotBlock(const GerberPlot& source, const GerberPlot& working, PlotBlockAction action,
                           QRectF regionMm, qint64 dx, qint64 dy, const GerberPlot* imported) {
    using Action=PlotBlockAction;
    const auto reject=[](const QString& reason) { PlotBlock r; r.error=reason; return r; };
    const bool read=action==Action::Read, append=action==Action::Copy || read;
    if (!source.error.isEmpty() || !working.error.isEmpty() || working.operations.size()!=working.marks.size())
        return reject(QStringLiteral("当前光绘副本不可用。"));
    if (read) {
        if (!imported || imported->operations.isEmpty() || !imported->error.isEmpty()) return reject(QStringLiteral("请先读入有效光绘块。"));
        if (imported->metric!=source.metric) return reject(QStringLiteral("光绘块必须使用相同的源单位。"));
    } else if (!regionMm.isValid()) return reject(QStringLiteral("右界须大于左界，上界须大于下界。"));
    if ((action==Action::Move || action==Action::Copy) && !dx && !dy)
        return reject(QStringLiteral("移动或复制需要非零偏移。"));
    if (dx<=-20000000000LL || dx>=20000000000LL || dy<=-20000000000LL || dy>=20000000000LL)
        return reject(QStringLiteral("偏移超限。"));
    PlotBlock result;
    if (append) result.operations=working.operations;
    const auto& input=read ? *imported : working;
    const auto region=regionMm.adjusted(-1e-9,-1e-9,1e-9,1e-9);
    for (qsizetype n=0; n<input.operations.size(); ++n) {
        auto op=input.operations[n];
        if (read) {
            const auto a=source.tools.constFind(op.aperture), b=input.tools.constFind(op.aperture);
            if (a==source.tools.cend() || b==input.tools.cend() || a->shape!=b->shape || a->width!=b->width || a->height!=b->height)
                return reject(QStringLiteral("D%1 光圈缺失或尺寸、形状冲突。未插入。").arg(op.aperture));
        } else {
            const auto bounds=input.marks[n].area.boundingRect();
            const bool inside=region.contains(bounds), outside=!region.intersects(bounds);
            if (!inside && !outside) ++result.crossing;
            if (!(action==Action::OutsideDelete ? outside : inside)) {
                if (!append && action!=Action::Write) result.operations.append(op);
                continue;
            }
        }
        ++result.affected;
        if (!op.dark) ++result.clears;
        if (action==Action::InsideDelete || action==Action::OutsideDelete) continue;
        if (action!=Action::Write) {
            const auto fits=[](qint64 n,qint64 delta) { return n>-10000000000LL-delta && n<10000000000LL-delta; };
            if (!fits(op.x,dx) || !fits(op.endX,dx) || !fits(op.y,dy) || !fits(op.endY,dy))
                return reject(QStringLiteral("偏移后存在超出光绘坐标范围的图元。"));
            op.x+=dx; op.endX+=dx; op.y+=dy; op.endY+=dy;
        }
        result.operations.append(op);
    }
    if (!result.affected) return reject(QStringLiteral("没有符合范围的完整图元。"));
    if (result.operations.size()>3000) return reject(QStringLiteral("结果超过 3000 个图元。"));
    return result;
}
}
