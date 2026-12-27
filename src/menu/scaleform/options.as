function wetInstallOptions(screenClass, pause)
{
   if (screenClass == undefined || screenClass.prototype.wetOriginalLoad != undefined)
      return;
   var wetOptions = screenClass.prototype;
   wetOptions.wetPauseOptions = pause;
   wetOptions.wetOriginalLoad = wetOptions.onLoad;
   wetOptions.wetOriginalButtonAdded = wetOptions.onMenuButtonAdded;
   wetOptions.wetOriginalSelect = wetOptions.onMenuSelect;
   wetOptions.wetOriginalBack = wetOptions.goToParentScreen;
   wetOptions.wetOriginalFocus = wetOptions.onMenuFocusChanged;
   wetOptions.wetOriginalPadDown = wetOptions.onPadDown;
   wetOptions.wetOriginalPadUp = wetOptions.onPadUp;
   wetOptions.wetOriginalSuspend = wetOptions.suspendScreen;
   wetOptions.wetOriginalUnload = wetOptions.onUnload;
   wetOptions.wetSections = ["Display","Graphics","Controls","Game"];

   wetOptions.onLoad = function()
   {
      var menu = this.menu_mc;
      menu.wetOriginalInit = menu.init;
      var screen = this;
      menu.init = function(spec)
      {
         if (screen.wetPauseOptions)
         {
            spec.captions.push("PC SETTINGS");
            spec.buttons.push("MenuPauseButton_mc");
            spec.offsetY -= 28;
            spec.spacing -= 8;
         }
         else if (spec.captions[3] == "$$SharedMenu_chngstordev")
         {
            spec.captions.push("PC SETTINGS");
            spec.offsetY -= 23;
         }
         screen.wetStockSpec = spec;
         delete this.init;
         this.wetOriginalInit(spec);
         delete this.wetOriginalInit;
      };
      this.wetOriginalLoad();
   };

   wetOptions.onMenuButtonAdded = function(caption, button, index)
   {
      if (this.wetPage != undefined)
      {
         this.wetUpdateButton(button, index, caption);
         return;
      }
      if (caption != "PC SETTINGS")
      {
         this.wetOriginalButtonAdded(caption, button, index);
         return;
      }
      button.caption_txt.text = caption;
      if (flash.external.ExternalInterface.call("WetPcSettings", "available") != true)
         button.disable("init");
   };

   wetOptions.onMenuSelect = function(caption, button, index)
   {
      if (this.wetSwitching || this.wetIgnoreSelect != undefined)
         return;
      if (this.wetPage != undefined)
      {
         if (this.isActivated)
            this.wetSelect(index);
         return;
      }
      if (caption != "PC SETTINGS")
      {
         this.wetOriginalSelect(caption, button, index);
         return;
      }
      if (this.isActivated && flash.external.ExternalInterface.call("WetPcSettings", "open") == true)
      {
         this.wetStockFocus = index;
         this.wetShowRoot(0);
      }
   };

   wetOptions.wetBuildMenu = function(spec, title)
   {
      this.wetSwitching = true;
      this.menu_mc.suspend();
      this.wetNextSpec = spec;
      this.wetNextTitle = title;
      this.wetTransitionTimer = setInterval(this,"wetCommitMenu",1);
   };

   wetOptions.wetCommitMenu = function()
   {
      clearInterval(this.wetTransitionTimer);
      if (!this.isActivated)
      {
         this.wetCancelTransition();
         return;
      }
      var menu = this.menu_mc;
      this._gamePad.removeListener(menu);
      menu.menuItemHolder_mc.removeMovieClip();
      menu.init(this.wetNextSpec);
      this.wetTitleField().text = this.wetNextTitle;
      this.wetShowRowStatus(this.wetNextSpec.focus);
      delete this.wetNextSpec;
      delete this.wetNextTitle;
      menu.showItems(true);
      this.playSound("menu_select");
      this.wetReadyAt = getTimer() + 250;
      this.wetReleaseDeadline = this.wetReadyAt + 750;
      this.wetTransitionTimer = setInterval(this,"wetActivateMenu",16);
   };

   wetOptions.wetActivateMenu = function()
   {
      var now = getTimer();
      if (this.isActivated && (now < this.wetReadyAt ||
          (this.wetHeldPad != undefined && now < this.wetReleaseDeadline)))
         return;
      var held = this.wetHeldPad;
      this.wetCancelTransition();
      if (this.isActivated)
      {
         if (held == "A" || held == "X")
            this.wetIgnoreSelect = held;
         this.menu_mc.activate();
      }
   };

   wetOptions.wetCancelTransition = function()
   {
      clearInterval(this.wetTransitionTimer);
      delete this.wetTransitionTimer;
      delete this.wetNextSpec;
      delete this.wetNextTitle;
      delete this.wetHeldPad;
      delete this.wetIgnoreSelect;
      this.wetSwitching = false;
   };

   wetOptions.suspendScreen = function()
   {
      this.wetCancelBinding();
      this.wetCancelCompare();
      this.wetCancelTransition();
      this.wetOriginalSuspend();
   };

   wetOptions.onUnload = function()
   {
      this.wetCancelBinding();
      this.wetCancelCompare();
      this.wetCancelTransition();
      if (this.wetOriginalUnload != undefined)
         this.wetOriginalUnload();
   };

   wetOptions.onPadDown = function(button, pad)
   {
      if (button == "A" || (button == "X" && pad == "PS3") ||
          button == "B" || button == "BACK" || button == "CIRCLE")
         this.wetHeldPad = button;
      if (!this.wetSwitching)
         this.wetOriginalPadDown(button,pad);
   };

   wetOptions.onPadUp = function(button, pad)
   {
      if (this.wetHeldPad == button)
         delete this.wetHeldPad;
      if (this.wetIgnoreSelect == button)
         delete this.wetIgnoreSelect;
      if (this.wetOriginalPadUp != undefined)
         this.wetOriginalPadUp(button,pad);
   };

   wetOptions.goToParentScreen = function()
   {
      if (this.wetSwitching)
         return;
      if (this.wetPage == undefined)
      {
         this.wetOriginalBack();
         return;
      }
      if (this.wetPage == "Bindings")
      {
         this.wetShowSection("Controls",0);
         return;
      }
      if (this.wetPage == "BIND ACTIONS" || this.wetPage == "CAPTURE")
      {
         this.wetCancelBinding();
         this.wetShowBindings();
         return;
      }
      if (this.wetPage != "ROOT")
      {
         this.wetShowRoot(this.wetSectionFocus);
         return;
      }
      if (flash.external.ExternalInterface.call("WetPcSettings", "dirty") == true)
      {
         this.wetPage = "CONFIRM";
         this.wetBuildList(["APPLY AND BACK","DISCARD AND BACK","CANCEL"], "SAVE CHANGES?", 0);
         return;
      }
      this.wetRestoreOptions();
   };

   wetOptions.wetRestoreOptions = function()
   {
      delete this.wetPage;
      delete this.wetRows;
      this.wetStockSpec.focus = this.wetStockFocus;
      this.wetBuildMenu(this.wetStockSpec, this.getString("$$SharedMenu_optionstitle"));
   };

   wetOptions.wetTitleField = function()
   {
      return this.wetPauseOptions ? this.title_mc.caption_txt : this.menu_mc.title_txt;
   };

   wetOptions.wetBuildList = function(captions, title, focus)
   {
      this.wetBuildMenu({buttons:"MenuButton_mc",spacing:-15,offsetY:86,withTransition:this.wetPauseOptions ? 0 : 1,
                         captions:captions,focus:focus,_gamePad:this._gamePad},title);
   };

   wetOptions.wetShowRoot = function(focus)
   {
      this.wetPage = "ROOT";
      this.wetBuildList(["DISPLAY","GRAPHICS","CONTROLS","GAME","APPLY"],"PC SETTINGS",focus);
   };

   wetOptions.wetReadRows = function()
   {
      var source = flash.external.ExternalInterface.call("WetPcSettings", "page", this.wetPage);
      this.wetRows = typeof(source) == "string" && source.length > 0 ? source.split("\n") : [];
   };

   wetOptions.wetShowSection = function(section, offset, focus)
   {
      this.wetPage = section;
      this.wetOffset = offset;
      this.wetReadRows();
      var captions = [];
      var types = [];
      var action = section == "Controls" ? "KEY BINDINGS" : section == "Graphics" ? "COMPARE GRAPHICS" : undefined;
      this.wetPageSize = action != undefined ? 3 : 4;
      this.wetActionButton = -1;
      var end = Math.min(this.wetRows.length, offset + this.wetPageSize);
      for (var index = offset; index < end; index++)
      {
         var row = this.wetRows[index].split("\t");
         captions.push(row[0]);
         types.push(row[1] == "t" ? "OnOffButton_mc" : row[1] == "s" ? "TenStepsButton_mc" : "MenuButton_mc");
      }
      this.wetVisibleRows = captions.length;
      if (action != undefined)
      {
         this.wetActionButton = captions.length;
         captions.push(action);
         types.push("MenuButton_mc");
      }
      if (this.wetRows.length > this.wetPageSize)
      {
         captions.push("NEXT PAGE  " + (offset / this.wetPageSize + 1) + "/" + Math.ceil(this.wetRows.length / this.wetPageSize));
         types.push("MenuButton_mc");
      }
      if (captions.length == 0)
      {
         captions.push("UNAVAILABLE");
         types.push("MenuButton_mc");
      }
      this.wetBuildMenu({buttons:types,spacing:-13,offsetY:69,withTransition:this.wetPauseOptions ? 0 : 1,
                         captions:captions,focus:focus == undefined ? 0 : focus,_gamePad:this._gamePad},section.toUpperCase());
   };

   wetOptions.wetFitText = function(field, width)
   {
      if (field == undefined || field.text.length == 0)
         return;
      var format = field.getTextFormat();
      if (field.wetOriginalSize == undefined)
         field.wetOriginalSize = format.size;
      format.size = field.wetOriginalSize;
      field.setTextFormat(format);
      if (field.textWidth > width)
      {
         format.size = Math.floor(format.size * width / field.textWidth);
         field.setTextFormat(format);
      }
   };

   wetOptions.wetFitButton = function(button, kind)
   {
      var width = kind == "s" || kind == "t" ? 200 : 290;
      this.wetFitText(button.caption_txt,width);
      this.wetFitText(button.captionSelected_mc.caption_txt,width);
      this.wetFitText(button.caption_sel_shadow_txt,width);
      this.wetFitText(button.caption_disabled_txt,width);
   };

   wetOptions.wetIsSection = function()
   {
      return this.wetPage != undefined && this.wetPage != "ROOT" && this.wetPage != "CONFIRM" &&
             this.wetPage != "BIND ACTIONS" && this.wetPage != "CAPTURE";
   };

   wetOptions.wetUpdateButton = function(button, index, caption)
   {
      if (!this.wetIsSection() || index >= this.wetVisibleRows)
      {
         button.caption_txt.text = caption;
         return;
      }
      var row = this.wetRows[this.wetOffset + index].split("\t");
      var restart = row[4].substr(1);
      var label = row[0].toUpperCase() + (restart.length > 0 ? " " + restart : "");
      button.caption_txt.text = row[1] == "t" ? label : label + "  " + row[2].toUpperCase();
      if (row[4].charAt(0) == "0")
         button.disable("init");
      else
         button.enable("init");
      if (row[1] == "t")
         button.setControlState(Number(row[3]));
      if (row[1] == "s")
         button.setControlLevel(Number(row[3]));
      this.wetFitButton(button,row[1]);
   };

   wetOptions.wetShowRowStatus = function(index)
   {
      if (!this.wetIsSection())
         return;
      var status = this.wetPage.toUpperCase();
      if (index < this.wetVisibleRows)
      {
         var row = this.wetRows[this.wetOffset + index].split("\t");
         if (row[5].length > 0)
            status = row[5];
      }
      else if (index == this.wetActionButton && this.wetPage == "Graphics" && !this.wetPauseOptions)
         status = "PAUSE A MISSION TO COMPARE";
      this.wetTitleField().text = status;
      this.wetFitText(this.wetTitleField(),290);
   };

   wetOptions.onMenuFocusChanged = function(caption, button, index, initializing)
   {
      this.wetOriginalFocus(caption,button,index,initializing);
      if (!initializing && this.wetIsSection())
      {
         for (var row = 0; row < this.wetVisibleRows; row++)
            this.wetUpdateButton(this.menu_mc.buttons[row],row,"");
         this.wetShowRowStatus(index);
      }
   };

   wetOptions.wetSelect = function(index)
   {
      if (this.wetPage == "ROOT")
      {
         if (index < this.wetSections.length)
         {
            this.wetSectionFocus = index;
            this.wetShowSection(this.wetSections[index],0);
         }
         else
         {
            flash.external.ExternalInterface.call("WetPcSettings", "apply");
            this.wetTitleField().text = flash.external.ExternalInterface.call("WetPcSettings", "status");
         }
         return;
      }
      if (this.wetPage == "CONFIRM")
      {
         if (index == 1)
         {
            flash.external.ExternalInterface.call("WetPcSettings", "discard");
            this.wetRestoreOptions();
         }
         else if (index == 0)
         {
            if (flash.external.ExternalInterface.call("WetPcSettings", "apply") == true)
               this.wetRestoreOptions();
            else
            {
               this.wetTitleField().text = flash.external.ExternalInterface.call("WetPcSettings", "status");
               this.wetFitText(this.wetTitleField(),290);
            }
         }
         else
            this.wetShowRoot(this.wetSectionFocus);
         return;
      }
      if (this.wetPage == "CAPTURE" || this.wetPage == "BIND ACTIONS")
         this.wetSelectBinding(index);
      else if (index == this.wetActionButton)
      {
         if (this.wetPage == "Controls") this.wetShowSection("Bindings",0);
         else this.wetCompare();
      }
      else if (index < this.wetVisibleRows)
      {
         if (this.wetPage == "Bindings") this.wetBindingActions(index);
         else this.wetChange(index,1);
      }
      else if (this.wetRows.length > this.wetPageSize)
         this.wetShowSection(this.wetPage,this.wetOffset + this.wetPageSize < this.wetRows.length ? this.wetOffset + this.wetPageSize : 0);
   };

   wetOptions.wetChange = function(index, direction)
   {
        if (!this.isActivated || this.wetSwitching || !this.wetIsSection() || this.wetPage == "Bindings" ||
           index >= this.wetVisibleRows || this.menu_mc.buttons[index].btnDisabled)
         return;
      flash.external.ExternalInterface.call("WetPcSettings", "move", this.wetPage,
                                            String(this.wetOffset + index),String(direction));
      this.wetReadRows();
      for (var row = 0; row < this.wetVisibleRows; row++)
         this.wetUpdateButton(this.menu_mc.buttons[row],row,"");
      this.wetShowRowStatus(index);
      this.playSound("menu_toggle_value");
   };

   wetOptions.onMenuDecrease = function(caption, button, index) { this.wetChange(index,-1); };
   wetOptions.onMenuIncrease = function(caption, button, index) { this.wetChange(index,1); };
}

wetInstallOptions(_global.screens.COptionsScreen,false);
wetInstallOptions(_global.screens.CPauseOptionsScreen,true);
