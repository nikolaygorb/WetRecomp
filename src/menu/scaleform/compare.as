function wetInstallCompare(screenClass)
{
   if (screenClass == undefined || screenClass.prototype.wetCompare != undefined)
      return;
   var wetOptions = screenClass.prototype;

   wetOptions.wetCompare = function()
   {
      if (!this.wetPauseOptions || this.wetCompareTimer != undefined)
         return;
      if (flash.external.ExternalInterface.call("WetPcSettings","compare") != true)
      {
         this.wetTitleField().text = "NOTHING TO COMPARE";
         this.wetFitText(this.wetTitleField(),290);
         return;
      }
      this.wetCompareTimer = setInterval(this,"wetPollCompare",50);
   };

   wetOptions.wetPollCompare = function()
   {
      if (flash.external.ExternalInterface.call("WetPcSettings","compare_poll") != true)
         return;
      this.wetCancelCompare();
      if (this.isActivated)
         this.wetShowSection(this.wetPage,this.wetOffset,this.wetActionButton);
   };

   wetOptions.wetCancelCompare = function()
   {
      clearInterval(this.wetCompareTimer);
      delete this.wetCompareTimer;
   };
}

wetInstallCompare(_global.screens.COptionsScreen);
wetInstallCompare(_global.screens.CPauseOptionsScreen);
