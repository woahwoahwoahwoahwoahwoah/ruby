#include "FrameView.h"
#include <QQuickWindow>
#include <QSGSimpleTextureNode>

FrameView::FrameView(QQuickItem* parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents);
}

void FrameView::setImage(const QImage& image)
{
    m_image = image;
    m_dirty = true;
    update();
    emit imageChanged();
}

QSGNode* FrameView::updatePaintNode(QSGNode* node, UpdatePaintNodeData*)
{
    if (m_image.isNull() || width() <= 0 || height() <= 0) {
        delete node;
        return nullptr;
    }
    auto* picture = static_cast<QSGSimpleTextureNode*>(node);
    if (!picture) {
        picture = new QSGSimpleTextureNode;
        picture->setOwnsTexture(true);
        picture->setFiltering(QSGTexture::Linear);
        m_dirty = true;
    }
    if (m_dirty) {
        picture->setTexture(window()->createTextureFromImage(m_image, QQuickWindow::TextureIsOpaque));
        m_dirty = false;
    }
    picture->setRect(boundingRect());
    return picture;
}
