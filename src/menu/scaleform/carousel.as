var wetCarousel = _global.screens.CMainMenuScreen == undefined ? undefined : _global.screens.CMainMenuScreen.prototype;
if (wetCarousel != undefined && wetCarousel.wetOriginalPadDown == undefined)
{
   wetCarousel.wetOriginalPadDown = wetCarousel.onPadDown;
   wetCarousel.wetOriginalPadUp = wetCarousel.onPadUp;
   wetCarousel.wetOriginalMenuString = wetCarousel.updateMenuString;

   wetCarousel.wetPointerTextHit = function(field, point)
   {
      return field._visible && field.text.length > 0 && point.x >= field._x && point.y >= field._y &&
             point.x < field._x + field._width && point.y < field._y + field._height;
   };

   wetCarousel.wetPointerTarget = function(x, y)
   {
      if (this.carousel_playing)
         return undefined;
      var caption = this.carousel_fwd_mc[this.carouselFrames[this.carousel_focus] + "_caption_mc"];
      var captionPoint = {x:x,y:y};
      caption.globalToLocal(captionPoint);
      if (this.wetExitConfirm)
      {
         var choices = caption.caption02_txt;
         if (!this.wetPointerTextHit(choices,captionPoint))
            return undefined;
         return captionPoint.y < choices._y + choices._height / 2 ? "yes" : "no";
      }
      if (this.wetPointerTextHit(caption.caption_txt,captionPoint) ||
          this.wetPointerTextHit(caption.caption02_txt,captionPoint))
         return "select";
      if (this.resume_mc._visible && this.resume_mc.hitTest(x,y,false))
         return "resume";
      if (this.navigate_mc._visible && this.navigate_mc.hitTest(x,y,false))
      {
         var point = {x:x,y:y};
         this.navigate_mc.globalToLocal(point);
         var bounds = this.navigate_mc.getBounds(this.navigate_mc);
         return point.x < (bounds.xMin + bounds.xMax) / 2 ? "left" : "right";
      }
      return undefined;
   };

   wetCarousel.wetPointerHover = function(target)
   {
      if (this.wetExitConfirm && (target == "yes" || target == "no") && this.wetExitYes != (target == "yes"))
      {
         this.wetExitYes = target == "yes";
         this.syncCarousel();
         this.playSound("menu_change_selection");
      }
   };

   wetCarousel.wetPointerSelect = function(target)
   {
      if (target == "left" || target == "right")
         this.onPadDown(target == "left" ? "LEFT" : "RIGHT","X360");
      else if (target == "resume")
         this.onPadDown("X","X360");
      else
      {
         this.wetPointerHover(target);
         this.onPadDown("A","X360");
         this.onPadUp("A","X360");
      }
   };

   wetCarousel.wetShowSlot = function(slot)
   {
      delete this.wetExitConfirm;
      delete this.wetExitArmed;
      delete this.wetExitYes;
      this.wetExitSelected = slot == 4;
      this.carousel_focus = this.wetExitSelected ? 0 : slot;
      this.wetHighlightRubi();
      this.syncCarousel();
   };

   wetCarousel.wetHighlightRubi = function()
   {
      if (this.wet_rubi_mc == undefined)
         return;
      var color = new Color(this.wet_rubi_mc);
      if (this.wetExitSelected)
      {
         if (this.wetRubiColor == undefined)
            this.wetRubiColor = color.getTransform();
         color.setTransform({ra:120,ga:115,ba:108,aa:100,rb:24,gb:13,bb:6,ab:0});
      }
      else if (this.wetRubiColor != undefined)
      {
         color.setTransform(this.wetRubiColor);
         delete this.wetRubiColor;
      }
   };

   wetCarousel.wetExitChoices = function(field, glyph)
   {
      var spacing = 12;
      if (field.wetOriginalHeight == undefined)
      {
         field.wetOriginalHeight = field._height;
         field.wetOriginalLeading = Number(field.getTextFormat().leading) || 0;
      }
      field.multiline = true;
      field._height = field.wetOriginalHeight * 2 + spacing;
      field.text = (this.wetExitYes ? glyph : "") + "YES\n" + (this.wetExitYes ? "" : glyph) + "NO";
      var format = new TextFormat();
      format.leading = field.wetOriginalLeading + spacing;
      field.setTextFormat(format);
   };

   wetCarousel.updateMenuString = function(carousel)
   {
      this.wetOriginalMenuString(carousel);
      var caption = carousel[this.carouselFrames[this.carousel_focus] + "_caption_mc"];
      var fields = [caption.caption02_txt, caption.shadow02_txt];
      for (var index = 0; index < fields.length; index++)
      {
         var field = fields[index];
         if (field.wetOriginalHeight != undefined)
         {
            field._height = field.wetOriginalHeight;
            field.multiline = false;
            var format = new TextFormat();
            format.leading = field.wetOriginalLeading;
            field.setTextFormat(format);
         }
      }
      if (!this.wetExitSelected)
         return;
      var glyph = "[MM" + this.selectButtonCode + "b]";
      var shadow = "[MM" + this.selectButtonCode + "g]";
      caption.caption_txt.text = this.wetExitConfirm ? "EXIT GAME?" : "";
      caption.shadow_txt.text = caption.caption_txt.text;
      if (this.wetExitConfirm)
      {
         this.wetExitChoices(caption.caption02_txt, glyph);
         this.wetExitChoices(caption.shadow02_txt, shadow);
      }
      else
      {
         caption.caption02_txt.text = glyph + "EXIT GAME";
         caption.shadow02_txt.text = shadow + "EXIT GAME";
      }
      caption.caption_txt.setImageSubstitutions(this.textSubstitutions);
      caption.shadow_txt.setImageSubstitutions(this.textSubstitutions);
      caption.caption02_txt.setImageSubstitutions(this.textSubstitutions);
      caption.shadow02_txt.setImageSubstitutions(this.textSubstitutions);
   };

   wetCarousel.onPadDown = function(button, pad)
   {
      if (!this.isActivated)
         return;
      var select = button == "A" || (button == "X" && pad == "PS3");
      var back = button == "B" || button == "BACK" || button == "CIRCLE";
      if (this.wetExitConfirm)
      {
         if (select && this.wetExitArmed)
         {
            if (!this.wetExitYes)
               this.wetShowSlot(4);
            else if (flash.external.ExternalInterface.call("WetPcSettings", "exit") == true)
               this.isActivated = false;
         }
         else if (back)
            this.wetShowSlot(4);
         else if (button == "UP" || button == "DOWN" || button == "LEFT" || button == "RIGHT")
         {
            this.wetExitYes = button == "UP" || button == "LEFT";
            this.syncCarousel();
            this.playSound("menu_change_selection");
         }
         return;
      }
      if (select && this.wetExitSelected)
      {
         this.wetExitConfirm = true;
         this.wetExitArmed = false;
         this.wetExitYes = false;
         this.syncCarousel();
         this.playSound("menu_select");
         return;
      }
      if (!this.carousel_playing && (button == "LEFT" || button == "RIGHT"))
      {
         var slot = this.wetExitSelected ? 4 : this.carousel_focus;
         var next = (slot + (button == "LEFT" ? 1 : 4)) % 5;
         if (this.wetExitSelected || next == 4)
         {
            this.wetShowSlot(next);
            this.playSound(button == "LEFT" ? "carrousel_left" : "carrousel_right");
            return;
         }
      }
      if (this.wetExitSelected && (back || (button == "X" && pad == "X360") || button == "SQUARE"))
         this.wetShowSlot(0);
      this.wetOriginalPadDown(button,pad);
   };

   wetCarousel.onPadUp = function(button, pad)
   {
      if (this.wetExitConfirm && (button == "A" || (button == "X" && pad == "PS3")))
         this.wetExitArmed = true;
      if (this.wetOriginalPadUp != undefined)
         this.wetOriginalPadUp(button,pad);
   };
}
