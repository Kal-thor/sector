import QtQuick
import QtTest
import "../../src/qml" as Fences
TestCase {
 id: test
 name: "DrawFence"
 width: 640; height: 500; visible: true; when: windowShown
 property var calls: []
 property var backend: ({
   drawing: true,
   finishDrawing: function(screen,x,y,w,h) { test.calls.push(["finish",screen,x,y,w,h]); return ""; },
   cancelDrawing: function() { test.calls.push(["cancel"]); }
 })
 Component { id: factory; Fences.DrawOverlay {} }
 function make(drawing) {
   calls=[];
   return createTemporaryObject(factory,test,{backend:Object.assign({},backend,{drawing:drawing}),screenName:"DP-1",width:640,height:500});
 }
 function test_hiddenUnlessDrawing() {
   var o=make(false);verify(!o.visible);
   o=make(true);verify(o.visible);
 }
 function test_leftDragDrawsBox() {
   var o=make(true);
   mousePress(o,100,120);mouseMove(o,160,170);mouseMove(o,300,250);
   var band=findChild(o,"drawBand");verify(band.visible);
   compare([band.x,band.y,band.width,band.height],[100,120,200,130]);
   mouseRelease(o,300,250);
   compare(calls,[["finish","DP-1",100,120,200,130]]);
 }
 function test_dragUpAndLeftNormalises() {
   var o=make(true);
   mousePress(o,300,250);mouseMove(o,200,200);mouseMove(o,90,80);mouseRelease(o,90,80);
   compare(calls,[["finish","DP-1",90,80,210,170]]);
 }
 function test_rightDragAlsoDraws() {
   var o=make(true);
   mousePress(o,50,60,Qt.RightButton);mouseMove(o,100,100,-1,Qt.RightButton);mouseMove(o,250,200,-1,Qt.RightButton);mouseRelease(o,250,200,Qt.RightButton);
   compare(calls,[["finish","DP-1",50,60,200,140]]);
 }
 function test_escapeCancels() {
   var o=make(true);tryVerify(function(){return o.activeFocus;});
   keyClick(Qt.Key_Escape);
   compare(calls,[["cancel"]]);
 }
 function test_clickWithoutDragCancels() {
   var o=make(true);
   mouseClick(o,200,200);
   compare(calls.length,1);compare(calls[0][4],0);compare(calls[0][5],0);
 }
}
