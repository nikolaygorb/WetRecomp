function wetInstallBindings(screenClass)
{
   if (screenClass == undefined || screenClass.prototype.wetBindingActions != undefined)
      return;
   var wetOptions = screenClass.prototype;

   wetOptions.wetBindingActions = function(index)
   {
      this.wetBindingOffset = this.wetOffset;
      this.wetBindingIndex = this.wetOffset + index;
      this.wetPage = "BIND ACTIONS";
      var row = this.wetRows[this.wetBindingIndex].split("\t");
      this.wetBuildList(["REPLACE","ADD","CLEAR","CANCEL"],row[0].toUpperCase(),0);
   };

   wetOptions.wetShowBindings = function()
   {
      this.wetShowSection("Bindings",this.wetBindingOffset,this.wetBindingIndex - this.wetBindingOffset);
   };

   wetOptions.wetSelectBinding = function(index)
   {
      if (this.wetPage == "CAPTURE" || index == 3)
      {
         this.wetCancelBinding();
         this.wetShowBindings();
         return;
      }
      var binding = String(this.wetBindingIndex);
      if (index == 2)
      {
         flash.external.ExternalInterface.call("WetPcSettings","binding_clear",binding);
         this.wetShowBindings();
         return;
      }
      if (flash.external.ExternalInterface.call("WetPcSettings","binding_begin",binding,index == 1 ? "add" : "replace") != true)
         return;
      this.wetPage = "CAPTURE";
      this.wetBuildList(["CANCEL"],"PRESS KEY OR MOUSE BUTTON",0);
      this.wetBindingDeadline = getTimer() + 10000;
      this.wetBindingTimer = setInterval(this,"wetPollBinding",50);
   };

   wetOptions.wetPollBinding = function()
   {
      if (!this.isActivated || getTimer() >= this.wetBindingDeadline)
         this.wetCancelBinding();
      else if (flash.external.ExternalInterface.call("WetPcSettings","binding_poll") != true)
         return;
      else
      {
         clearInterval(this.wetBindingTimer);
         delete this.wetBindingTimer;
      }
      if (this.isActivated)
      {
         this.wetCancelTransition();
         this.wetShowBindings();
      }
   };

   wetOptions.wetCancelBinding = function()
   {
      if (this.wetBindingTimer == undefined)
         return;
      clearInterval(this.wetBindingTimer);
      delete this.wetBindingTimer;
      flash.external.ExternalInterface.call("WetPcSettings","binding_cancel");
   };}

wetInstallBindings(_global.screens.COptionsScreen);
wetInstallBindings(_global.screens.CPauseOptionsScreen);
