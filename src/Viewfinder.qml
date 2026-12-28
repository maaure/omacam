import QtQuick
import QtMultimedia

Item {
    id: root

    VideoOutput {
        id: videoOutput
        anchors.fill: parent
        fillMode: VideoOutput.PreserveAspectFit
        transform: Scale {
            origin.x: videoOutput.width / 2
            xScale: backend.mirrored ? -1 : 1
        }
        Component.onCompleted: backend.attachVideoSink(videoOutput.videoSink)
        Component.onDestruction: backend.attachVideoSink(null)
    }
}
