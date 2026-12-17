var wetApplication = _global.CApplication.prototype;
if (wetApplication.wetPointerPoll == undefined)
{
   wetApplication.wetPointerOriginalInit = wetApplication.init;
   wetApplication.wetPointerOriginalDispose = wetApplication.dispose;
   wetApplication.wetPointerOriginalUnload = wetApplication.onUnload;

   wetApplication.init = function(transition)
   {
      this.wetPointerOriginalInit(transition);
      if (this.wetPointerTimer == undefined)
         this.wetPointerTimer = setInterval(this,"wetPointerPoll",16);
   };

   wetApplication.wetPointerStop = function()
   {
      clearInterval(this.wetPointerTimer);
      delete this.wetPointerTimer;
      delete this.wetPointerDown;
      if (this.wetPointerKey != undefined)
      {
         flash.external.ExternalInterface.call("WetPcSettings","pointer_release",this.wetPointerKey);
         delete this.wetPointerKey;
      }
   };

   wetApplication.dispose = function(transition)
   {
      this.wetPointerStop();
      this.wetPointerOriginalDispose(transition);
   };

   wetApplication.onUnload = function()
   {
      this.wetPointerStop();
      if (this.wetPointerOriginalUnload != undefined)
         this.wetPointerOriginalUnload();
   };

   wetApplication.wetPointerPoll = function()
   {
      var screen = this.getCurrentScreenRef();
      if (screen == undefined || screen.id == "blank" || screen.id == "start" || screen.id == "auto_save")
         return;
      var menu = screen.menu_mc;
      var buttons = menu != undefined ? menu.buttons : undefined;
      var ready = screen.isActivated && !screen.wetSwitching && screen.wetPage != "CAPTURE";
      if (this.wetPointerKey == undefined || this.wetPointerScreen != screen ||
          this.wetPointerButtons != buttons || this.wetPointerReady != ready)
      {
         this.wetPointerScreen = screen;
         this.wetPointerButtons = buttons;
         this.wetPointerReady = ready;
         this.wetPointerKey = this.defaultScreen_str + ":" + screen.id + ":" + getTimer();
         delete this.wetPointerDown;
      }
      var events = flash.external.ExternalInterface.call("WetPcSettings","pointer",this.wetPointerKey);
      if (events == "!")
         delete this.wetPointerDown;
      if (!ready || typeof events != "string" || events == "!")
         return;
      var samples = events.split(";");
      for (var index = 0; index < samples.length - 1; index++)
      {
         this.wetPointerEvent(screen,menu,samples[index].split(","));
         if (!screen.isActivated || screen.wetSwitching || this.getCurrentScreenRef() != screen)
         {
            delete this.wetPointerDown;
            return;
         }
      }
   };

   wetApplication.wetPointerEvent = function(screen, menu, event)
   {
      var action = event[0];
      var x = Number(event[1]);
      var y = Number(event[2]);
      if (action == "b")
      {
         delete this.wetPointerDown;
         this.wetPointerBack(screen);
         return;
      }
      var list = menu != undefined && menu.isActivated && menu.buttons.length > 0;
      if (action == "+" || action == "-")
      {
         delete this.wetPointerDown;
         if (list)
            menu.focusPrevNextButton(action == "-");
         else if (screen.wetPointerTarget != undefined)
            screen.onPadDown(screen.wetExitConfirm ? (action == "+" ? "UP" : "DOWN") :
                             (action == "+" ? "LEFT" : "RIGHT"),"X360");
         return;
      }

      var target;
      if (x >= 0 && y >= 0)
      {
         if (list)
         {
            var nearest = Infinity;
            for (var row = 0; row < menu.buttons.length; row++)
            {
               var button = menu.buttons[row];
               if (!button._visible)
                  continue;
               // Some screens rotate the entire list and overlap the bounds of adjacent rows.
               var point = {x:x,y:y};
               button.globalToLocal(point);
               var bounds = button.getBounds(button);
               var distance = Math.abs(point.y - (bounds.yMin + bounds.yMax) / 2);
               if (distance < nearest && point.x >= bounds.xMin && point.x <= bounds.xMax &&
                   point.y >= bounds.yMin && point.y <= bounds.yMax)
               {
                  target = row;
                  nearest = distance;
               }
            }
         }
         else if (screen.wetPointerTarget != undefined)
            target = screen.wetPointerTarget(x,y);
         if (target == undefined && screen.back_mc != undefined && screen.back_mc._visible && screen.back_mc.hitTest(x,y,false))
            target = "back";
      }
      if (target != undefined)
      {
         if (typeof target == "number")
            menu.setButtonFocus(target);
         else if (screen.wetPointerHover != undefined)
            screen.wetPointerHover(target);
      }
      if (action == "d")
         this.wetPointerDown = target;
      else if (action == "u")
      {
         var pressed = this.wetPointerDown;
         delete this.wetPointerDown;
         if (target == undefined || target !== pressed)
            return;
         if (target == "back")
            this.wetPointerBack(screen);
         else if (typeof target == "number")
         {
            var selected = menu.buttons[target];
            var left = selected.arrowLeft_selected_mc;
            var right = selected.arrowRight_selected_mc;
            if (left != undefined && left._visible && left.hitTest(x,y,false))
               menu.onPadDown("LEFT","X360");
            else if (right != undefined && right._visible && right.hitTest(x,y,false))
               menu.onPadDown("RIGHT","X360");
            else
               menu.onButtonRelease(target);
         }
         else if (screen.wetPointerSelect != undefined)
            screen.wetPointerSelect(target);
      }
   };

   wetApplication.wetPointerBack = function(screen)
   {
      screen.onPadDown("B","X360");
      if (screen.onPadUp != undefined)
         screen.onPadUp("B","X360");
   };
}
